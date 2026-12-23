// Meshes and terrain made into the simple renderer's parts: one colour a face,
// pairs of triangles that are nearly one flat piece made one face of four
// corners, and large meshes cut by place.
#include <algorithm>
#include <cmath>
#include <cstring>
#include <utility>

#include "render/simple/scenery.hpp"

namespace strata::render::simple {
namespace {

struct Face {
    uint32_t corner[4];
    int count;
    glm::vec3 color, normal, middle;
    int cell;
};

uint32_t pack(const glm::vec3& c) {
    auto byte = [](float v) {
        return v >= 1.0f ? 255u : v > 0.0f ? static_cast<uint32_t>(v * 255.0f + 0.5f) : 0u;
    };
    return byte(c.x) << 16 | byte(c.y) << 8 | byte(c.z);
}

glm::vec3 unitOr(const glm::vec3& v) {
    const float d = glm::dot(v, v);
    return d > 1e-20f ? v * (1.0f / std::sqrt(d)) : glm::vec3(0.0f, 1.0f, 0.0f);
}

// Joins b onto a when they share an edge and look as one.
bool join(Face& a, const Face& b) {
    if (a.count != 3 || b.count != 3 || glm::dot(a.normal, b.normal) < 0.97f) return false;
    const glm::vec3 d = glm::abs(a.color - b.color);
    if (std::max(d.x, std::max(d.y, d.z)) > 0.04f) return false;
    for (int i = 0; i < 3; ++i) {
        const uint32_t u = a.corner[i], v = a.corner[(i + 1) % 3];
        for (int j = 0; j < 3; ++j) {
            if (b.corner[j] != v || b.corner[(j + 1) % 3] != u) continue;
            const uint32_t t = a.corner[(i + 2) % 3], other = b.corner[(j + 2) % 3];
            a.corner[0] = v;
            a.corner[1] = t;
            a.corner[2] = u;
            a.corner[3] = other;
            a.count = 4;
            a.color = (a.color + b.color) * 0.5f;
            a.middle = (a.middle + b.middle) * 0.5f;
            return true;
        }
    }
    return false;
}

// The faces of one cell as parts; points at the same place are one.
void cut(const std::vector<Face>& faces, size_t from, size_t to, const std::vector<glm::vec3>& points, int32_t kind,
         std::vector<Part>& out) {
    Part part;
    auto finish = [&]() {
        if (part.faces.empty()) return;
        part.min = part.max = part.points[0];
        for (const glm::vec3& p : part.points) {
            part.min = glm::min(part.min, p);
            part.max = glm::max(part.max, p);
        }
        part.kind = kind;
        out.push_back(std::move(part));
        part = Part{};
    };
    for (size_t f = from; f < to; ++f) {
        const Face& face = faces[f];
        if (part.faces.size() >= Scenery::kMostFaces ||
            part.points.size() + static_cast<size_t>(face.count) > Scenery::kMostPoints) {
            finish();
        }
        PartFace made{{0, 0, 0, 255}, pack(face.color), face.normal};
        for (int i = 0; i < face.count; ++i) {
            const glm::vec3& p = points[face.corner[i]];
            // The one just put is the likeliest; bit for bit, without a call.
            uint32_t want[3];
            std::memcpy(want, &p, sizeof want);
            size_t at = part.points.size();
            while (at > 0) {
                uint32_t have[3];
                std::memcpy(have, &part.points[at - 1], sizeof have);
                if (((have[0] ^ want[0]) | (have[1] ^ want[1]) | (have[2] ^ want[2])) == 0) break;
                --at;
            }
            if (at == 0) {
                part.points.push_back(p);
                at = part.points.size();
            }
            --at;
            made.corner[i] = static_cast<uint8_t>(at);
        }
        part.faces.push_back(made);
    }
    finish();
}

}  // namespace

float TerrainGrid::height(float x, float z) const {
    const float fx = std::min(std::max((x - origin.x) / side, 0.0f), static_cast<float>(nx) - 0.001f);
    const float fz = std::min(std::max((z - origin.y) / side, 0.0f), static_cast<float>(nz) - 0.001f);
    const int i = static_cast<int>(fx), j = static_cast<int>(fz);
    const float u = fx - static_cast<float>(i), v = fz - static_cast<float>(j);
    const float* at = heights.data() + j * (nx + 1) + i;
    const float near = at[0] + (at[1] - at[0]) * u, far = at[nx + 1] + (at[nx + 2] - at[nx + 1]) * u;
    return near + (far - near) * v;
}

glm::vec3 TerrainGrid::color(float x, float z) const {
    const float fx = std::min(std::max((x - origin.x) / side - 0.5f, 0.0f), static_cast<float>(nx) - 1.001f);
    const float fz = std::min(std::max((z - origin.y) / side - 0.5f, 0.0f), static_cast<float>(nz) - 1.001f);
    const int i = static_cast<int>(fx), j = static_cast<int>(fz);
    const float u = fx - static_cast<float>(i), v = fz - static_cast<float>(j);
    const glm::vec3* at = colors.data() + j * nx + i;
    const glm::vec3 near = at[0] + (at[1] - at[0]) * u, far = at[nx] + (at[nx + 1] - at[nx]) * u;
    return near + (far - near) * v;
}

SceneMeshData* Scenery::find(uint32_t id) {
    // Ids only go up, and the terrain's 0 is first: the list is in order. (A
    // game that moves a hundred meshes a frame pays for a walk of the list.)
    const auto at = std::lower_bound(meshes_.begin(), meshes_.end(), id,
                                     [](const SceneMeshData& m, uint32_t want) { return m.id < want; });
    return id != 0 && at != meshes_.end() && at->id == id ? &*at : nullptr;
}

StrataStatus Scenery::add(const StrataMesh& mesh, uint32_t flags, uint32_t& id) {
    constexpr uint32_t kKnown =
        STRATA_MESH_UNLIT | STRATA_MESH_TRANSLUCENT | STRATA_MESH_COLORS_RGBA | STRATA_MESH_FLAT_NORMALS;
    if (mesh.positions == nullptr || mesh.indices == nullptr || mesh.vertex_count < 3 ||
        mesh.vertex_count > STRATA_MAX_MESH_VERTICES || mesh.index_count <= 0 || mesh.index_count % 3 != 0 ||
        (flags & ~kKnown) != 0 || meshes_.size() >= STRATA_MAX_MESHES) {
        return STRATA_ERROR_INVALID_ARGUMENT;
    }
    std::vector<glm::vec3> points(static_cast<size_t>(mesh.vertex_count));
    glm::vec3 lo(1e30f), hi(-1e30f), centre(0.0f);
    for (size_t i = 0; i < points.size(); ++i) {
        points[i] = glm::vec3(mesh.positions[3 * i], mesh.positions[3 * i + 1], mesh.positions[3 * i + 2]);
        if (!std::isfinite(points[i].x + points[i].y + points[i].z)) return STRATA_ERROR_INVALID_ARGUMENT;
        lo = glm::min(lo, points[i]);
        hi = glm::max(hi, points[i]);
        centre += points[i];
    }
    centre *= 1.0f / static_cast<float>(points.size());

    const size_t stride = (flags & STRATA_MESH_COLORS_RGBA) != 0 ? 4 : 3;
    const bool translucent = (flags & STRATA_MESH_TRANSLUCENT) != 0;
    // No see-through here: solid, and paler the more of it would show through.
    const float solid = translucent ? 0.25f + 0.75f * std::min(std::max(mesh.color[3], 0.0f), 1.0f) : 1.0f;
    std::vector<Face> faces;
    faces.reserve(static_cast<size_t>(mesh.index_count) / 3);
    float volume = 0.0f;
    for (int32_t t = 0; t + 2 < mesh.index_count; t += 3) {
        Face face{};
        face.count = 3;
        glm::vec3 color(0.0f), normal(0.0f);
        for (int k = 0; k < 3; ++k) {
            const uint32_t i = mesh.indices[t + k];
            if (i >= static_cast<uint32_t>(mesh.vertex_count)) return STRATA_ERROR_INVALID_ARGUMENT;
            face.corner[k] = i;
            color += mesh.colors != nullptr ? glm::vec3(mesh.colors[stride * i], mesh.colors[stride * i + 1],
                                                        mesh.colors[stride * i + 2])
                                            : glm::vec3(mesh.color[0], mesh.color[1], mesh.color[2]);
            if (mesh.normals != nullptr) {
                normal += glm::vec3(mesh.normals[3 * i], mesh.normals[3 * i + 1], mesh.normals[3 * i + 2]);
            }
        }
        const glm::vec3 a = points[face.corner[0]], b = points[face.corner[1]], c = points[face.corner[2]];
        const glm::vec3 area = glm::cross(b - a, c - a);
        if (!(glm::dot(area, area) > 1e-20f)) continue;
        face.color = color * (solid / 3.0f);
        face.normal = unitOr(area);
        face.middle = (a + b + c) * (1.0f / 3.0f);
        volume += glm::dot(area, face.middle - centre);
        // The normals given say which side is out.
        if (mesh.normals != nullptr && glm::dot(normal, area) < 0.0f) {
            std::swap(face.corner[1], face.corner[2]);
            face.normal = -face.normal;
        }
        faces.push_back(face);
    }
    // A see-through shell is drawn from both sides by the full renderer, so its
    // winding may be either; here it is turned outwards.
    if (translucent && mesh.normals == nullptr && volume < 0.0f) {
        for (Face& f : faces) {
            std::swap(f.corner[1], f.corner[2]);
            f.normal = -f.normal;
        }
    }

    // Pairs of neighbours in the list, as quads and boxes are handed over.
    size_t kept = 0;
    for (size_t i = 0; i < faces.size(); ++i) {
        if (kept > 0 && join(faces[kept - 1], faces[i])) continue;
        faces[kept++] = faces[i];
    }
    faces.resize(kept);

    SceneMeshData made;
    made.unlit = (flags & STRATA_MESH_UNLIT) != 0;
    // Cut by place, so that what is far can be drawn before what is near; a
    // thing of a few faces stays whole.
    const float cell = std::max(std::max(hi.x - lo.x, hi.z - lo.z) / 8.0f, 2.5f);
    const bool whole = faces.size() <= kMostFaces;
    const bool onTerrain = !meshes_.empty() && meshes_[0].id == 0;
    for (Face& f : faces) {
        const int x = whole ? 0 : static_cast<int>((f.middle.x - lo.x) / cell);
        const int z = whole ? 0 : static_cast<int>((f.middle.z - lo.z) / cell);
        // Flat and at the bottom: drawn with the ground, under what stands.
        float top = -1e30f, bottom = 1e30f;
        for (int k = 0; k < f.count; ++k) {
            top = std::max(top, points[f.corner[k]].y);
            bottom = std::min(bottom, points[f.corner[k]].y);
        }
        const bool flat = onTerrain && !made.unlit && f.normal.y > 0.99f && top - bottom < 0.02f && top <= 0.3f;
        f.cell = (flat ? 0 : 1 << 20) + z * 1024 + x;
    }
    // By cell, in the order given within one: keys are sorted, not the faces.
    std::vector<std::pair<int, uint32_t>> order(faces.size());
    for (size_t i = 0; i < faces.size(); ++i) order[i] = {faces[i].cell, static_cast<uint32_t>(i)};
    std::sort(order.begin(), order.end());
    std::vector<Face> sorted;
    sorted.reserve(faces.size());
    for (const auto& [at, i] : order) sorted.push_back(faces[i]);
    faces.swap(sorted);
    for (size_t from = 0, to = 0; from < faces.size(); from = to) {
        while (to < faces.size() && faces[to].cell == faces[from].cell) ++to;
        cut(faces, from, to, points, faces[from].cell < (1 << 20) ? kFlatItem : kPartItem, made.parts);
    }
    made.id = id = next_++;
    meshes_.push_back(std::move(made));
    ++generation_;
    return STRATA_OK;
}

bool Scenery::remove(uint32_t id) {
    SceneMeshData* m = find(id);
    if (m == nullptr) return false;
    meshes_.erase(meshes_.begin() + (m - meshes_.data()));
    ++generation_;
    return true;
}

void Scenery::clear() {
    const bool terrain = !meshes_.empty() && meshes_[0].id == 0;
    meshes_.resize(terrain ? 1 : 0);
    ++generation_;
}

bool Scenery::transform(uint32_t id, const float* model) {
    SceneMeshData* m = find(id);
    if (m == nullptr) return false;
    glm::mat4 to(1.0f);
    if (model != nullptr) std::memcpy(&to[0][0], model, sizeof to);
    // Word by word: the library's memcmp goes byte by byte, and most of a
    // game's meshes are told the same place frame after frame.
    uint32_t a[16], b[16], differ = 0;
    std::memcpy(a, &to, sizeof a);
    std::memcpy(b, &m->model, sizeof b);
    for (int i = 0; i < 16; ++i) differ |= a[i] ^ b[i];
    if (differ == 0) return true;
    m->model = to;
    m->moved = model != nullptr;
    ++m->version;
    return true;
}

bool Scenery::show(uint32_t id, bool visible) {
    SceneMeshData* m = find(id);
    if (m == nullptr) return false;
    if (m->visible != visible) ++m->version;
    m->visible = visible;
    return true;
}

StrataStatus Scenery::terrain(const StrataTerrainTile* tile) {
    if (tile != nullptr && (tile->heights == nullptr || !(tile->cell_size > 0.0f) || tile->samples_x < 2 ||
                            tile->samples_x > 1025 || tile->samples_z < 2 || tile->samples_z > 1025)) {
        return STRATA_ERROR_INVALID_ARGUMENT;
    }
    if (!meshes_.empty() && meshes_[0].id == 0) meshes_.erase(meshes_.begin());
    ++generation_;
    grid_ = TerrainGrid{};
    if (tile == nullptr) return STRATA_OK;
    const int cellsX = tile->samples_x - 1, cellsZ = tile->samples_z - 1;
    // Several samples a face, so that the whole stays within what can be drawn.
    int step = 1;
    while (((cellsX + step - 1) / step) * ((cellsZ + step - 1) / step) > kTerrainFaces) ++step;
    const int nx = (cellsX + step - 1) / step, nz = (cellsZ + step - 1) / step;
    auto sample = [&](int i, int j) { return static_cast<size_t>(j) * static_cast<size_t>(tile->samples_x) + static_cast<size_t>(i); };
    auto corner = [&](int i, int j) {
        const int x = std::min(i * step, cellsX), z = std::min(j * step, cellsZ);
        return glm::vec3(tile->origin[0] + static_cast<float>(x) * tile->cell_size,
                         tile->origin[1] + tile->heights[sample(x, z)],
                         tile->origin[2] + static_cast<float>(z) * tile->cell_size);
    };
    grid_.origin = glm::vec2(tile->origin[0], tile->origin[2]);
    grid_.side = static_cast<float>(step) * tile->cell_size;
    grid_.nx = nx;
    grid_.nz = nz;
    grid_.colors.assign(static_cast<size_t>(nx) * static_cast<size_t>(nz), glm::vec3(0.0f));
    for (int j = 0; j <= nz; ++j) {
        for (int i = 0; i <= nx; ++i) grid_.heights.push_back(corner(i, j).y);
    }
    SceneMeshData made;
    constexpr int kBlockSide = 6;  // faces a side of one part
    for (int bz = 0; bz < nz; bz += kBlockSide) {
        for (int bx = 0; bx < nx; bx += kBlockSide) {
            const int w = std::min(kBlockSide, nx - bx), h = std::min(kBlockSide, nz - bz);
            std::vector<glm::vec3> points;
            for (int j = 0; j <= h; ++j) {
                for (int i = 0; i <= w; ++i) points.push_back(corner(bx + i, bz + j));
            }
            std::vector<Face> faces;
            for (int j = 0; j < h; ++j) {
                for (int i = 0; i < w; ++i) {
                    Face face{};
                    face.count = 4;
                    const uint32_t a = static_cast<uint32_t>(j * (w + 1) + i), across = static_cast<uint32_t>(w + 1);
                    face.corner[0] = a;
                    face.corner[1] = a + across;
                    face.corner[2] = a + across + 1;
                    face.corner[3] = a + 1;
                    face.normal = unitOr(glm::cross(points[face.corner[2]] - points[a],
                                                    points[face.corner[3]] - points[face.corner[1]]));
                    if (tile->colors != nullptr) {
                        glm::vec3 sum(0.0f);
                        int n = 0;
                        for (int z = (bz + j) * step; z <= std::min((bz + j + 1) * step, cellsZ); ++z) {
                            for (int x = (bx + i) * step; x <= std::min((bx + i + 1) * step, cellsX); ++x, ++n) {
                                const float* c = tile->colors + 3 * sample(x, z);
                                sum += glm::vec3(c[0], c[1], c[2]);
                            }
                        }
                        face.color = sum * (1.0f / static_cast<float>(n));
                    } else {
                        face.color = glm::vec3(tile->color[0], tile->color[1], tile->color[2]);
                    }
                    grid_.colors[static_cast<size_t>((bz + j) * nx + bx + i)] = face.color;
                    faces.push_back(face);
                }
            }
            cut(faces, 0, faces.size(), points, kTerrainItem, made.parts);
        }
    }
    meshes_.insert(meshes_.begin(), std::move(made));
    return STRATA_OK;
}

}  // namespace strata::render::simple
