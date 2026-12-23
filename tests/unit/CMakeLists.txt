add_executable(strata-unit-tests
    main.cpp
    test_abi.cpp
    test_host_target.cpp
    test_drive.cpp
    test_drive_characterization.cpp
    test_drive_ports.cpp
    test_golden.cpp
    test_log.cpp
    test_primitive_mesh.cpp
    test_cascades.cpp
    test_frustum.cpp
    test_clusters.cpp
    test_sun.cpp
    test_lights.cpp
    test_lighting_validation.cpp
    test_terrain_mesh.cpp
    test_static_mesh.cpp
    test_ray_pick.cpp
    test_depth_readback.cpp
    test_pass_list.cpp
    test_post_fx.cpp
    test_overlay.cpp
    test_image_compare.cpp
    test_image_png.cpp
    test_glsl_es.cpp
    test_headless_driver.cpp
    test_kit_lights.cpp
    test_kit_camera.cpp
    test_grid_relay.cpp
    test_scene_file.cpp
    test_simple_renderer.cpp
    # Compiled in rather than linked: the strata_scene library exists only with
    # STRATA_BUILD_TOOLS, and it links the shared strata, not strata_static.
    ${PROJECT_SOURCE_DIR}/tools/common/scene_file.cpp
    # strata-golden's core and its file adapters, tested with fakes and a
    # temporary directory (the engine adapter needs a GPU; the goldens and
    # the CLI parity run cover it).
    ${PROJECT_SOURCE_DIR}/tools/strata-golden/golden.cpp
    ${PROJECT_SOURCE_DIR}/tools/strata-golden/adapters/directory_scene_source.cpp
    ${PROJECT_SOURCE_DIR}/tools/strata-golden/adapters/png_golden_directory.cpp
    ${PROJECT_SOURCE_DIR}/tools/strata-golden/adapters/png_file_sink.cpp)
find_package(Threads REQUIRED)
target_link_libraries(strata-unit-tests PRIVATE strata_static Threads::Threads)
# test_simple_renderer.cpp reads scenes and goldens from the source tree.
target_compile_definitions(strata-unit-tests PRIVATE STRATA_SOURCE_DIR="${PROJECT_SOURCE_DIR}")
# test_kit_lights.cpp and test_kit_camera.cpp include the web kit's header
# (without STRATA_KIT_MAIN), test_grid_relay.cpp the grid relay's;
# test_scene_file.cpp includes the scene format's.
target_include_directories(strata-unit-tests PRIVATE ${PROJECT_SOURCE_DIR}/web/kit
                                                     ${PROJECT_SOURCE_DIR}/web/kit/grid-relay
                                                     ${PROJECT_SOURCE_DIR}/tools/common
                                                     ${PROJECT_SOURCE_DIR}/tools/strata-golden)
strata_set_warnings(strata-unit-tests)
add_test(NAME strata-unit-tests COMMAND strata-unit-tests)

# Compile-only: the web kit's example scene built as against the 0.7.0
# library's strata.h (ABI 1.12), with every newer name poisoned, so a kit call
# that needs a newer ABI without an STRATA_ABI_MINOR guard fails the build.
# See kit_abi_floor.h. `#pragma GCC poison` is GCC and Clang only.
if(CMAKE_CXX_COMPILER_ID MATCHES "GNU|Clang")
    add_library(strata-kit-abi-floor OBJECT ${PROJECT_SOURCE_DIR}/web/kit/example/main.cpp
                                            ${PROJECT_SOURCE_DIR}/web/kit/grid-relay/main.cpp)
    target_include_directories(strata-kit-abi-floor PRIVATE ${PROJECT_SOURCE_DIR}/include
                                                            ${PROJECT_SOURCE_DIR}/web/kit)
    target_compile_options(strata-kit-abi-floor PRIVATE -include ${CMAKE_CURRENT_SOURCE_DIR}/kit_abi_floor.h)
    strata_set_warnings(strata-kit-abi-floor)
endif()
