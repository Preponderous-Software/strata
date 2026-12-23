#!/bin/sh
# Builds the village for the P32: build.sh OUT_NAME [P32CXX_DIR]
set -eu
out=$1 cxx=${2:-${P32CXX:?where p32cxx is}}
cd "$(dirname "$0")/../../.."
exec "$cxx/build.sh" -o "$out" --heap 3m -std=c++20 -DSTRATA_SIMPLE_ONLY -DSTRATA_STATIC -DSTRATA_BUILDING_LIBRARY \
    -DSTRATA_VERSION_STRING='"p32"' -Iinclude -Isrc "-I${GLM:?where glm is}" \
    src/capi_common.cpp src/struct_layout.cpp src/render/sun.cpp src/render/frustum.cpp src/render/scene_math.cpp \
    src/render/simple/fill.cpp src/render/simple/core.cpp src/render/simple/shapes.cpp src/render/simple/shadows.cpp \
    src/render/simple/retained.cpp src/render/simple/lamps.cpp src/render/simple/scenery.cpp src/render/simple/night.cpp src/render/simple/parts.cpp \
    src/render/simple/capi.cpp examples/village-day-simple/village.cpp examples/village-day-simple/p32/main.cpp
