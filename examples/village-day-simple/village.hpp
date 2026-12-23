// The village through a day, drawn by the simple renderer, with nothing of
// the platform in it: the caller reads the scene file, owns the clock, the
// keys and the screen, and hands in the memory to draw into. Only strata.h is
// used, so it builds against either Strata.
#pragma once

#include <cstddef>
#include <cstdint>
#include <vector>

#include "strata/strata.h"

namespace village {

class Village {
public:
    ~Village();

    // Parses the scene's text (the `item` lines of tests/scenes/*.scene) and
    // makes the engine. False if either fails; see strata_last_error().
    bool start(const char* sceneText, size_t length, int width, int height);

    // Seconds since the last step: the day passes and the camera drifts.
    void step(float seconds);
    void turn(float radians) { turned_ += radians; }
    void zoom(float factor);  // above 1 comes closer
    bool resize(int width, int height);
    void setTimeOfDay(float timeOfDay);  // [0, 1); 0.5 is noon
    float timeOfDay() const { return time_; }
    void pause(bool paused) { paused_ = paused; }

    // Draws into the caller's buffer (4-byte aligned, stride a multiple of 4):
    // one byte a dot, in the colours of palette().
    bool draw(uint8_t* pixels, int32_t capacity, int32_t stride);
    // The same frame as a list of triangles for the caller to draw.
    bool drawTriangles(StrataTriangleOutput output, void* user);
    // The same frame for a chip that keeps the village itself: the output's
    // draw function is called for it.
    bool drawScene(const StrataSceneOutput& output);
    bool palette(uint8_t rgb[768]);
    bool counts(uint32_t out[4]);  // strata_get_raster_counts
    int itemCount() const { return static_cast<int>(items_.size()); }

private:
    bool frame(bool submit = true);

    StrataEngine* engine_ = nullptr;
    bool handed_ = false;  // the engine has the items
    std::vector<StrataRenderItem> items_;
    int width_ = 0, height_ = 0;
    float time_ = 0.30f;  // morning
    float drift_ = 0.0f, turned_ = 0.0f, distance_ = 50.0f;
    bool paused_ = false;
};

}  // namespace village
