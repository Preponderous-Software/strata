// The headless surface's Mesa driver choice: llvmpipe on WSL2 (/dev/dxg),
// where Mesa's d3d12 driver can segfault inside eglInitialize, unless the
// host has chosen a driver itself. The choice is a pure function so it can be
// checked on any machine, WSL or not.
#include <cstring>
#include <map>
#include <string>

#include "core/error.hpp"
#include "platform/surface.hpp"
#include "test.hpp"

namespace {

std::map<std::string, std::string> g_env;

const char* fakeEnv(const char* name) {
    auto it = g_env.find(name);
    return it == g_env.end() ? nullptr : it->second.c_str();
}

const char* choose(bool hasDxg, std::map<std::string, std::string> env) {
    g_env = std::move(env);
    return strata::platform::headlessMesaDriverOverride(hasDxg, fakeEnv);
}

bool isLlvmpipe(const char* driver) { return driver != nullptr && std::strcmp(driver, "llvmpipe") == 0; }

}  // namespace

TEST(headless_driver_is_left_alone_without_dxg) {
    CHECK(choose(false, {}) == nullptr);
    CHECK(choose(false, {{"GALLIUM_DRIVER", "d3d12"}}) == nullptr);
}

TEST(headless_driver_is_llvmpipe_on_wsl_when_nothing_is_chosen) {
    CHECK(isLlvmpipe(choose(true, {})));
    CHECK(isLlvmpipe(choose(true, {{"DISPLAY", ":0"}, {"STRATA_GL_API", "gles3"}})));
}

TEST(headless_driver_respects_the_hosts_choice_on_wsl) {
    CHECK(choose(true, {{"GALLIUM_DRIVER", "d3d12"}}) == nullptr);
    CHECK(choose(true, {{"GALLIUM_DRIVER", "llvmpipe"}}) == nullptr);
    CHECK(choose(true, {{"LIBGL_ALWAYS_SOFTWARE", "1"}}) == nullptr);
    CHECK(choose(true, {{"LIBGL_ALWAYS_SOFTWARE", "0"}}) == nullptr);
    CHECK(choose(true, {{"MESA_LOADER_DRIVER_OVERRIDE", "zink"}}) == nullptr);
    CHECK(choose(true, {{"GALLIUM_DRIVER", ""}}) == nullptr);
}

// STRATA_GL_API and STRATA_DRIVE_SURFACE, the two environment switches the
// engine's start-up reads, as pure functions of their values.
TEST(gl_api_names_parse_and_anything_else_is_refused) {
    using strata::platform::GlApi;
    using strata::platform::parseGlApi;
    CHECK(parseGlApi(nullptr) == GlApi::Gl45);
    CHECK(parseGlApi("") == GlApi::Gl45);
    CHECK(parseGlApi("gl45") == GlApi::Gl45);
    CHECK(parseGlApi("gles3") == GlApi::Gles3);
    bool refused = false;
    try {
        parseGlApi("vulkan");
    } catch (const strata::Error& e) {
        refused = e.status() == STRATA_ERROR_INVALID_ARGUMENT && std::strstr(e.what(), "vulkan") != nullptr;
    }
    CHECK(refused);
}

TEST(drive_surface_override_turns_a_window_headless_and_ignores_the_rest) {
    using Outcome = strata::platform::DriveSurfaceChoice::Outcome;
    using strata::platform::chooseDriveSurface;
    const uint32_t flags = STRATA_FLAG_VSYNC | STRATA_FLAG_HIDDEN_WINDOW | STRATA_FLAG_DEBUG_CONTEXT;
    const auto headless = chooseDriveSurface(STRATA_SURFACE_WINDOW, flags, "headless");
    CHECK(headless.outcome == Outcome::Headless);
    CHECK(headless.surface == STRATA_SURFACE_HEADLESS);
    CHECK(headless.flags == static_cast<uint32_t>(STRATA_FLAG_DEBUG_CONTEXT));  // window-only flags dropped
    for (const char* keep : {static_cast<const char*>(nullptr), "", "window"}) {
        const auto c = chooseDriveSurface(STRATA_SURFACE_WINDOW, flags, keep);
        CHECK(c.outcome == Outcome::Unchanged);
        CHECK(c.surface == STRATA_SURFACE_WINDOW);
        CHECK(c.flags == flags);
    }
    const auto bad = chooseDriveSurface(STRATA_SURFACE_WINDOW, flags, "fullscreen");
    CHECK(bad.outcome == Outcome::Invalid);
    CHECK(bad.surface == STRATA_SURFACE_WINDOW && bad.flags == flags);
    // A surface that is not a window is never touched.
    const auto other = chooseDriveSurface(STRATA_SURFACE_HEADLESS, flags, "headless");
    CHECK(other.outcome == Outcome::Unchanged && other.surface == STRATA_SURFACE_HEADLESS && other.flags == flags);
}
