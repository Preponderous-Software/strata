// The village on the P32: a window on Ember's desktop, drawn by Strata's simple
// renderer straight into the window's memory, or by the graphics chip's
// triangle unit where the machine has one (T changes between them). Built with p32cxx's build.sh.
//
// Left/Right turn, Up/Down come closer or go away (the wheel presses them),
// - and + change the size, , and . the time of day, Space stops the day, Q ends.
#include <cstdio>
#include <cstdlib>
#include <cstring>

#include "../village.hpp"
#include "p32.h"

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
    int run(bool measure) {
        const int started = p32_ticks();
        size_t length = 0;
        char* scene = readFile(kScene, length);
        if (scene == nullptr) return fail("no scene");
        const int screen = p32_win_screen(0) & 0xFFFF;
        if (!window_.open(screen > 640 ? 3 : 0)) return fail("no window");
        if (!village_.start(scene, length, window_.width(), window_.height())) return fail(strata_last_error());
        std::free(scene);
        setPalette();
        onChip_ = canUseChip_ = window_.hasTriangleUnit();
        if (measure) bench(started);
        int last = p32_ticks();
        int frames = 0, since = last;
        while (!done_) {
            const int now = p32_ticks();
            village_.step(static_cast<float>(now - last) / kTicksPerSecond);
            last = now;
            if (!draw()) return fail(strata_last_error());
            window_.show();
            ++frames;
            if (now - since >= 2 * kTicksPerSecond) {
                tellSpeed(frames, now - since);
                if (measure) std::printf("%d frames in %d ticks\n", frames, now - since);
                frames = 0;
                since = now;
            }
            handleEvents();
        }
        return 0;
    }

private:
    bool draw() {
        if (onChip_) return village_.drawTriangles(&Window::triangles, &window_);
        return village_.draw(window_.pixels, window_.width() * window_.height(), window_.width());
    }

    static int fail(const char* why) {
        std::printf("strata: %s\n", why);
        return 1;
    }

    // The same eight views through a day every time, so two builds compare;
    // then the day stops at noon.
    void bench(int started) {
        const int ready = p32_ticks();
        for (int i = 0; i < 8; ++i) {
            village_.setTimeOfDay(0.27f + 0.09f * static_cast<float>(i));
            village_.turn(0.07f);
            if (!draw()) return;
            window_.show();
        }
        std::printf("start %d ticks; bench 8 frames in %d ticks\n", ready - started, p32_ticks() - ready);
        village_.turn(-0.56f);
        village_.setTimeOfDay(0.5f);
        village_.pause(paused_ = true);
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
            case 't': onChip_ = canUseChip_ && !onChip_; break;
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
    bool canUseChip_ = false, onChip_ = false;
    bool done_ = false, paused_ = false, held_ = false;
    int pointer_ = 0;
};

}  // namespace

int main(int argc, char** argv) {
    static Program program;
    return program.run(argc > 1 && std::strcmp(argv[1], "measure") == 0);
}
