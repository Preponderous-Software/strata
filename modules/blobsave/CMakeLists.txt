# Strata blobsave: the small binary save container (magic, version, length,
# payload, SHA-256), bounds-checked field readers and writers, and the save
# slot (temporary file + rename, previous save kept and fallen back to). No GL,
# no dependencies; C++17 only. See README.md.
#
# Built three ways:
#   - by Strata's top level (STRATA_WITH_BLOBSAVE, on by default);
#   - alone, by a game that fetches Strata with SOURCE_SUBDIR modules/blobsave
#     (or, on CMake < 3.18, populates it and adds this directory itself)
#     so its engine-free save code and tests never build the renderer;
#   - as its own project: cmake -S modules/blobsave -B build-blobsave.
cmake_minimum_required(VERSION 3.16)
if(CMAKE_CURRENT_SOURCE_DIR STREQUAL CMAKE_SOURCE_DIR)
    project(strata_blobsave LANGUAGES CXX)
    set(CMAKE_CXX_STANDARD 17)
    set(CMAKE_CXX_STANDARD_REQUIRED ON)
    set(CMAKE_CXX_EXTENSIONS OFF)
    option(STRATA_BUILD_TESTS "Build the unit tests" ON)
    set(STRATA_BLOBSAVE_STANDALONE ON)
endif()

# Fetched once alongside a full Strata build: the first definition wins.
if(TARGET strata_blobsave)
    return()
endif()

add_library(strata_blobsave STATIC src/sha256.cpp src/container.cpp src/slot.cpp)
target_include_directories(strata_blobsave PUBLIC
    $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>
    $<INSTALL_INTERFACE:include>)
target_compile_features(strata_blobsave PUBLIC cxx_std_17)
if(COMMAND strata_set_warnings)
    strata_set_warnings(strata_blobsave)
endif()
add_library(strata::blobsave ALIAS strata_blobsave)

if(STRATA_BUILD_TESTS)
    enable_testing()  # the top level enables testing only after the modules are added
    set(STRATA_BLOBSAVE_TEST_HARNESS "${CMAKE_CURRENT_SOURCE_DIR}/../../tests/unit")  # Strata's TEST/CHECK
    add_executable(strata-blobsave-tests
        ${STRATA_BLOBSAVE_TEST_HARNESS}/main.cpp
        tests/test_blobsave.cpp)
    target_include_directories(strata-blobsave-tests PRIVATE ${STRATA_BLOBSAVE_TEST_HARNESS})
    target_link_libraries(strata-blobsave-tests PRIVATE strata_blobsave)
    target_compile_definitions(strata-blobsave-tests PRIVATE
        STRATA_BLOBSAVE_FIXTURES="${CMAKE_CURRENT_SOURCE_DIR}/tests/fixtures")
    if(COMMAND strata_set_warnings)
        strata_set_warnings(strata-blobsave-tests)
    endif()
    if(EMSCRIPTEN)
        # Under Node the tests read the fixtures and write slots on the real filesystem.
        target_link_options(strata-blobsave-tests PRIVATE -sNODERAWFS=1)
    endif()
    add_test(NAME strata-blobsave-tests
             COMMAND strata-blobsave-tests
             WORKING_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}")
endif()
