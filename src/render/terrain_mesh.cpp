#include "render/terrain_mesh.hpp"

#include <algorithm>
#include <cmath>

#include <glm/glm.hpp>

#include "core/error.hpp"

namespace strata::render {

void validateTerrainTile(const StrataTerrainTile& t) {
    for (float v : t.origin) {
        if (!std::isfinite(v)) fail(STRATA_ERROR_INVALID_ARGUMENT, "terrain: origin is not finite");
    }
    if (!(t.cell_size > 0.0f) || !std::isfinite(t.cell_size)) {
        fail(STRATA_ERROR_INVALID_ARGUMENT, "terrain: cell_size must be positive and finite (got %g)",
             static_cast<double>(t.cell_size));
    }
    if (t.samples_x < kTerrainMinSamples || t.samples_x > kTerrainMaxSamples || t.samples_z < kTerrainMinSamples ||
        t.samples_z > kTerrainMaxSamples) {
        fail(STRATA_ERROR_INVALID_ARGUMENT, "terrain: samples must be %d..%d on each side (got %d x %d)",
             kTerrainMinSamples, kTerrainMaxSamples, t.samples_x, t.samples_z);
    }
    if (!t.heights) fail(STRATA_ERROR_INVALID_ARGUMENT, "terrain: heights is NULL");
    const size_t count = static_cast<size_t>(t.samples_x) * static_cast<size_t>(t.samples_z);
    for (size_t i = 0; i < count; ++i) {
        if (!std::isfinite(t.heights[i])) {
            fail(STRATA_ERROR_INVALID_ARGUMENT, "terrain: height %lu is not finite", static_cast<unsigned long>(i));
        }
    }
    if (t.colors) {
        for (size_t i = 0; i < count * 3; ++i) {
            if (!(t.colors[i] >= 0.0f) || !std::isfinite(t.colors[i])) {
                fail(STRATA_ERROR_INVALID_ARGUMENT, "terrain: colour of sample %lu must be finite and >= 0",
                     static_cast<unsigned long>(i / 3));
            }
        }
    } else {
        for (float v : t.color) {
            if (!(v >= 0.0f) || !std::isfinite(v)) {
                fail(STRATA_ERROR_INVALID_ARGUMENT, "terrain: color must be finite and >= 0");
            }
        }
    }
}

TerrainMesh buildTerrainMesh(const StrataTerrainTile& t) {
    validateTerrainTile(t);
    const int sx = t.samples_x, sz = t.samples_z;
    const float c = t.cell_size;
    auto height = [&](int x, int z) {
        x = std::clamp(x, 0, sx - 1);
        z = std::clamp(z, 0, sz - 1);
        return t.heights[static_cast<size_t>(z) * static_cast<size_t>(sx) + static_cast<size_t>(x)];
    };
    TerrainMesh mesh;
    mesh.vertices.reserve(static_cast<size_t>(sx) * static_cast<size_t>(sz) * TerrainMesh::kFloatsPerVertex);
    for (int z = 0; z < sz; ++z) {
        for (int x = 0; x < sx; ++x) {
            // Central differences; at an edge the step is one-sided, so halve the span.
            const float dx = static_cast<float>(std::min(x + 1, sx - 1) - std::max(x - 1, 0)) * c;
            const float dz = static_cast<float>(std::min(z + 1, sz - 1) - std::max(z - 1, 0)) * c;
            const float slopeX = (height(x + 1, z) - height(x - 1, z)) / dx;
            const float slopeZ = (height(x, z + 1) - height(x, z - 1)) / dz;
            const glm::vec3 n = glm::normalize(glm::vec3(-slopeX, 1.0f, -slopeZ));
            const size_t i = static_cast<size_t>(z) * static_cast<size_t>(sx) + static_cast<size_t>(x);
            const float* rgb = t.colors ? t.colors + i * 3 : t.color;
            const float v[TerrainMesh::kFloatsPerVertex] = {t.origin[0] + static_cast<float>(x) * c,
                                                            t.origin[1] + height(x, z),
                                                            t.origin[2] + static_cast<float>(z) * c,
                                                            n.x, n.y, n.z, rgb[0], rgb[1], rgb[2]};
            mesh.vertices.insert(mesh.vertices.end(), v, v + TerrainMesh::kFloatsPerVertex);
        }
    }
    mesh.indices.reserve(static_cast<size_t>(sx - 1) * static_cast<size_t>(sz - 1) * 6);
    for (int z = 0; z + 1 < sz; ++z) {
        for (int x = 0; x + 1 < sx; ++x) {
            const auto v00 = static_cast<uint32_t>(z * sx + x);
            const uint32_t v10 = v00 + 1, v01 = v00 + static_cast<uint32_t>(sx), v11 = v01 + 1;
            // Counter-clockwise seen from +Y.
            const uint32_t quad[6] = {v00, v01, v10, v10, v01, v11};
            mesh.indices.insert(mesh.indices.end(), quad, quad + 6);
        }
    }
    return mesh;
}

TerrainField makeTerrainField(const StrataTerrainTile& t) {
    TerrainField f;
    std::copy(t.origin, t.origin + 3, f.origin);
    f.cellSize = t.cell_size;
    f.samplesX = t.samples_x;
    f.samplesZ = t.samples_z;
    f.heights.assign(t.heights, t.heights + static_cast<size_t>(t.samples_x) * static_cast<size_t>(t.samples_z));
    return f;
}

namespace {
// The surface height under (x, z), or false off the tile.
bool terrainHeightAt(const TerrainField& f, float x, float z, float* out) {
    const float gx = (x - f.origin[0]) / f.cellSize, gz = (z - f.origin[2]) / f.cellSize;
    if (!(gx >= 0.0f && gz >= 0.0f && gx <= static_cast<float>(f.samplesX - 1) &&
          gz <= static_cast<float>(f.samplesZ - 1))) {
        return false;
    }
    const int x0 = std::min(static_cast<int>(gx), f.samplesX - 2), z0 = std::min(static_cast<int>(gz), f.samplesZ - 2);
    const float fx = gx - static_cast<float>(x0), fz = gz - static_cast<float>(z0);
    auto h = [&](int ix, int iz) {
        return f.heights[static_cast<size_t>(iz) * static_cast<size_t>(f.samplesX) + static_cast<size_t>(ix)];
    };
    const float top = h(x0, z0) * (1.0f - fx) + h(x0 + 1, z0) * fx;
    const float bottom = h(x0, z0 + 1) * (1.0f - fx) + h(x0 + 1, z0 + 1) * fx;
    *out = f.origin[1] + top * (1.0f - fz) + bottom * fz;
    return true;
}
}  // namespace

bool terrainBlocksSegment(const TerrainField& f, const float from[3], const float to[3]) {
    if (f.samplesX < 2 || f.samplesZ < 2) return false;
    const glm::vec3 a(from[0], from[1], from[2]), b(to[0], to[1], to[2]);
    const float length = glm::length(b - a);
    if (!(length > 0.0f) || !std::isfinite(length)) return false;
    const float step = std::max(0.5f * f.cellSize, length / 4096.0f);
    const int steps = std::max(1, static_cast<int>(std::ceil(length / step)));
    for (int i = 0; i <= steps; ++i) {
        const glm::vec3 p = a + (b - a) * (static_cast<float>(i) / static_cast<float>(steps));
        float surface = 0.0f;
        if (terrainHeightAt(f, p.x, p.z, &surface) && p.y < surface) return true;
    }
    return false;
}

}  // namespace strata::render
