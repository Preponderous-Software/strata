// The simple renderer (core.hpp) as the engine's renderer, and the surface it
// runs on: memory of a given size, with no context and no events.
#pragma once

#include <memory>

#include "platform/surface.hpp"
#include "render/renderer_interface.hpp"

namespace strata::render::simple {

std::unique_ptr<platform::Surface> createMemorySurface(int width, int height);
// The surface gives the picture's size at each frame and must outlive it.
std::unique_ptr<IRenderer> createSimpleRenderer(platform::Surface& surface, bool night);

}  // namespace strata::render::simple
