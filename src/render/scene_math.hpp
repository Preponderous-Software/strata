// Camera maths with no GL, shared by both renderers.
#pragma once

#include "strata/strata.h"

namespace strata::render {

// ABI 1.14. Projects a world point with `camera` onto a width x height
// drawable: pixels from its top-left (set to 0, 0 when not in front) and the
// distance along the view axis (the camera looks down -Z in view space).
// Returns whether the point is in front of the camera: that distance and its
// clip w are both > 0.
bool projectPoint(const StrataCamera& camera, int width, int height, const float world[3], float outPixels[2],
                  float* outDepth);

}  // namespace strata::render
