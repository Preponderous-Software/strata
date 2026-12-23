// The village on the P32: a window on Ember's desktop, drawn by Strata's simple
// renderer straight into the window's memory, or by the graphics chip where the
// machine has one that draws (T changes between them): from a scene it keeps in
// memory if it has a corner unit, else triangle by triangle. Built with
// p32cxx's build.sh. "measure" times eight views and then stands still; "live"
// times them and goes on through the day. "triangles" leaves the chip's corner
// unit alone, to compare.
//
// Left/Right turn, Up/Down come closer or go away (the wheel presses them),
// - and + change the size, , and . the time of day, Space stops the day, Q ends.
#include <cstdio>
#include <cstdlib>
#include <cstring>

#include "../village.hpp"
#include "p32.h"

// The C library here works its trigonometry out in doubles, which this machine
// has no hardware for: a few thousand cycles a call, a dozen calls a picture.
// These take its place with single precision throughout, good to about 2e-7
// for the angles a village has.
extern "C" float sinf(float x) {
    const float turns = x * 0.318309886f;
    const int k = static_cast<int>(turns + (turns < 0.0f ? -0.5f : 0.5f));
    const float half = static_cast<float>(k);
    const float r = (x - half * 3.14159274f) + half * 8.74227766e-8f;
    const float q = r * r;
    const float s =
        r + r * q * (-0.166666657f + q * (0.00833332557f + q * (-0.000198408241f + q * (2.75256188e-6f - q * 2.38889e-8f))));
    return (k & 1) != 0 ? -s : s;
}
extern "C" float cosf(float x) { return sinf(x + 1.57079637f); }
extern "C" float tanf(float x) { return sinf(x) / cosf(x); }

namespace {

constexpr int kTicksPerSecond = 100;
constexpr int kFirstColor = 128 << 8;
constexpr const char* kTitle = "Strata";
constexpr const char* kScene = "/lib/village.scene";

struct Size {
    int width, height;
};
constexpr Size kSizes[] = {{240, 136}, {320, 180}, {480, 270}, {640, 360}, {960, 540}, {1280, 680}};
constexpr int kSizeCount = sizeof kSizes / sizeof kSizes[0];
constexpr int kSceneBytes = 768 * 1024;

// The scene's text, or null. The caller frees it.
char* readFile(const char* path, size_t& length) {
    const int fd = p32_open(path, 0);
    if (fd < 0) return nullptr;
    size_t room = 1 << 16;
    auto* text = static_cast<char*>(std::malloc(room));
    length = 0;
    for (int n; text != nullptr && length < room && (n = p32_fread(fd, text + length, static_cast<int>(room - length))) > 0;) {
        length += static_cast<size_t>(n);
    }
    p32_close(fd);
    return text;
}

class Window {
public:
    bool open(int size) {
        const int id = p32_win_new(kSizes[size].width, kSizes[size].height, kTitle, id_ < 0 ? 0 : id_ << 8);
        if (id < 0) return false;
        pixels = p32_win_buffer();
        id_ = id;
        size_ = size;
        return true;
    }
    // Whether the machine draws triangles by itself: asked with one that lies
    // outside the picture.
    bool hasTriangleUnit() const {
        alignas(64) static const StrataScreenTriangle outside{};
        return p32_win_triangles(id_, &outside, 1, kFirstColor) == 0;
    }
    // Scene memory and a chip that draws from it, or null. Asked with a picture
    // of nothing.
    void* scene() const {
        void* memory = p32_win_scene(id_, kSceneBytes);
        return memory != nullptr && p32_win_scene_draw(id_, 0, kFirstColor) == 0 ? memory : nullptr;
    }
    // The picture drawn last is all there and on the screen.
    static void ready(void* self) { static_cast<Window*>(self)->show(); }
    static void drawScene(void* self, uint32_t block) {
        p32_win_scene_draw(static_cast<Window*>(self)->id_, static_cast<int>(block), kFirstColor);
    }
    static void triangles(void* self, const StrataScreenTriangle* list, int32_t count) {
        p32_win_triangles(static_cast<Window*>(self)->id_, list, count, kFirstColor);
    }
    void show() const { p32_win_present(id_, 0, 0, 0, 0); }
    void title(const char* text) const { p32_win_title(id_, text); }
    int size() const { return size_; }
    int width() const { return kSizes[size_].width; }
    int height() const { return kSizes[size_].height; }
    unsigned char* pixels = nullptr;

private:
    int id_ = -1;
    int size_ = 0;
};

class Program {
public:
    int run(bool measure, bool live, bool triangles) {
        const int started = p32_ticks();
        size_t length = 0;
        char* scene = readFile(kScene, length);
        if (scene == nullptr) return fail("no scene");
        const int screen = p32_win_screen(0) & 0xFFFF;
        if (!window_.open(screen > 640 ? 3 : 0)) return fail("no window");
        if (!village_.start(scene, length, window_.width(), window_.height())) return fail(strata_last_error());
        std::free(scene);
        setPalette();
        sceneMemory_ = triangles ? nullptr : window_.scene();
        onChip_ = canUseChip_ = sceneMemory_ != nullptr || window_.hasTriangleUnit();
        if (measure || live || triangles) bench(started, live);
        int last = p32_ticks();
        int frames = 0, since = last;
        while (!done_) {
            const int now = p32_ticks();
            village_.step(static_cast<float>(now - last) / kTicksPerSecond);
            last = now;
            if (!draw()) return fail(strata_last_error());
            if (!onScene()) window_.show();
            ++frames;
            if (now - since >= 2 * kTicksPerSecond) {
                tellSpeed(frames, now - since);
                if (measure || live || triangles) std::printf("%d frames in %d ticks\n", frames, now - since);
                frames = 0;
                since = now;
            }
            handleEvents();
        }
        return 0;
    }

private:
    bool onScene() const { return onChip_ && sceneMemory_ != nullptr; }

    // With a scene the picture shown is the one before: the chip draws while
    // the next is worked out.
    bool draw() {
        if (onScene()) {
            StrataSceneOutput out{};
            out.struct_size = sizeof out;
            out.capacity = kSceneBytes;
            out.memory = sceneMemory_;
            out.ready = &Window::ready;
            out.draw = &Window::drawScene;
            out.user = &window_;
            if (village_.drawScene(out)) return true;
            std::printf("strata: %s\n", strata_last_error());
            sceneMemory_ = nullptr;
        }
        if (onChip_) return village_.drawTriangles(&Window::triangles, &window_);
        return village_.draw(window_.pixels, window_.width() * window_.height(), window_.width());
    }

    static int fail(const char* why) {
        std::printf("strata: %s\n", why);
        return 1;
    }

    // The same eight views through a day every time, so two builds compare;
    // then the day stops at noon.
    void bench(int started, bool live) {
        const int ready = p32_ticks();
        for (int i = 0; i < 8; ++i) {
            village_.setTimeOfDay(0.27f + 0.09f * static_cast<float>(i));
            village_.turn(0.07f);
            if (!draw()) return;
            if (!onScene()) window_.show();
        }
        if (onScene()) window_.show();  // the last one
        std::printf("start %d ticks; bench 8 frames in %d ticks\n", ready - started, p32_ticks() - ready);
        village_.turn(-0.56f);
        village_.setTimeOfDay(0.5f);
        village_.pause(paused_ = !live);
    }

    void setPalette() {
        uint8_t rgb[768];
        if (!village_.palette(rgb)) return;
        for (int i = 128; i < 253; ++i) p32_palette(i, rgb[3 * i] << 16 | rgb[3 * i + 1] << 8 | rgb[3 * i + 2]);
    }

    void tellSpeed(int frames, int ticks) const {
        const int minutes = static_cast<int>(village_.timeOfDay() * 24.0f * 60.0f);
        const int tenths = frames * 10 * kTicksPerSecond / ticks;
        char text[40];
        std::snprintf(text, sizeof text, "%02d:%02d, %d.%d fps, %s", minutes / 60, minutes % 60, tenths / 10,
                      tenths % 10, onChip_ ? "chip" : "cpu");
        window_.title(text);
    }

    void resize(int by) {
        const int size = window_.size() + by;
        if (size < 0 || size >= kSizeCount || kSizes[size].width > (p32_win_screen(0) & 0xFFFF)) return;
        if (window_.open(size)) village_.resize(window_.width(), window_.height());
    }

    void handleEvents() {
        while (const int kind = p32_win_event(0)) {
            const int data = p32_sys_a2();
            if (kind == 6 || kind < 0) done_ = true;
            if (kind == 1) key(data >> 8 & 255, data & 255);
            const int x = static_cast<int16_t>(data & 0xFFFF);
            if (kind == 3) held_ = true;
            if (kind == 4) held_ = false;
            if (kind == 5 && held_) village_.turn(static_cast<float>(x - pointer_) * 0.006f);
            if (kind >= 3 && kind <= 5) pointer_ = x;
            if (kind == 10) resize(-window_.size());
        }
    }

    void key(int code, int letter) {
        switch (code) {
            case 128: village_.zoom(1.08f); break;
            case 129: village_.zoom(1.0f / 1.08f); break;
            case 130: village_.turn(-0.1f); break;
            case 131: village_.turn(0.1f); break;
            case 27: done_ = true; break;
            default: break;
        }
        switch (letter) {
            case 'q': done_ = true; break;
            case 't':
                window_.show();  // waits for the chip before anything else writes the window
                onChip_ = canUseChip_ && !onChip_;
                break;
            case ' ': village_.pause(paused_ = !paused_); break;
            case ',': village_.setTimeOfDay(village_.timeOfDay() - 0.01f); break;
            case '.': village_.setTimeOfDay(village_.timeOfDay() + 0.01f); break;
            case '-': resize(-1); break;
            case '+':
            case '=': resize(1); break;
            default: break;
        }
    }

    Window window_;
    village::Village village_;
    void* sceneMemory_ = nullptr;
    bool canUseChip_ = false, onChip_ = false;
    bool done_ = false, paused_ = false, held_ = false;
    int pointer_ = 0;
};

}  // namespace

int main(int argc, char** argv) {
    static Program program;
    const char* how = argc > 1 ? argv[1] : "";
    return program.run(std::strcmp(how, "measure") == 0, std::strcmp(how, "live") == 0, std::strcmp(how, "triangles") == 0);
}
