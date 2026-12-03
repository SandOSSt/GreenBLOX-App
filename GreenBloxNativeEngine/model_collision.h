#pragma once

#include "gltf_parser.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <limits>
#include <span>
#include <utility>
#include <vector>

namespace gbcollision {

struct Vec3 {
    float x = 0.0f;
    float y = 0.0f;
    float z = 0.0f;
};

struct Bounds {
    Vec3 minimum{
        std::numeric_limits<float>::max(),
        std::numeric_limits<float>::max(),
        std::numeric_limits<float>::max()
    };
    Vec3 maximum{
        std::numeric_limits<float>::lowest(),
        std::numeric_limits<float>::lowest(),
        std::numeric_limits<float>::lowest()
    };
};

namespace detail {

struct Triangle {
    Vec3 a;
    Vec3 b;
    Vec3 c;
};

struct Grid {
    size_t x = 0;
    size_t y = 0;
    size_t z = 0;
    std::vector<uint8_t> occupied;
    std::vector<Bounds> tightBounds;
};

struct MergedBox {
    gbglb::CollisionBox box{};
    size_t x = 0;
    size_t y = 0;
    size_t z = 0;
    size_t width = 0;
    size_t height = 0;
    size_t depth = 0;
};

inline Vec3 Subtract(Vec3 a, Vec3 b) {
    return { a.x - b.x, a.y - b.y, a.z - b.z };
}

inline Vec3 Cross(Vec3 a, Vec3 b) {
    return {
        a.y * b.z - a.z * b.y,
        a.z * b.x - a.x * b.z,
        a.x * b.y - a.y * b.x
    };
}

inline float Dot(Vec3 a, Vec3 b) {
    return a.x * b.x + a.y * b.y + a.z * b.z;
}

inline void Include(Bounds& bounds, Vec3 point) {
    bounds.minimum.x = std::min(bounds.minimum.x, point.x);
    bounds.minimum.y = std::min(bounds.minimum.y, point.y);
    bounds.minimum.z = std::min(bounds.minimum.z, point.z);
    bounds.maximum.x = std::max(bounds.maximum.x, point.x);
    bounds.maximum.y = std::max(bounds.maximum.y, point.y);
    bounds.maximum.z = std::max(bounds.maximum.z, point.z);
}

inline Vec3 ReadPoint(const uint8_t* bytes) {
    Vec3 point{};
    std::memcpy(&point.x, bytes, sizeof(float));
    std::memcpy(&point.y, bytes + sizeof(float), sizeof(float));
    std::memcpy(&point.z, bytes + sizeof(float) * 2, sizeof(float));
    return point;
}

inline bool SeparatedOnAxis(
    Vec3 axis, Vec3 a, Vec3 b, Vec3 c, Vec3 halfExtents) {
    const float axisLengthSquared = Dot(axis, axis);
    if (axisLengthSquared <= 1e-16f) return false;
    const float projectionA = Dot(a, axis);
    const float projectionB = Dot(b, axis);
    const float projectionC = Dot(c, axis);
    const float minimum = std::min({ projectionA, projectionB, projectionC });
    const float maximum = std::max({ projectionA, projectionB, projectionC });
    const float radius =
        halfExtents.x * std::abs(axis.x) +
        halfExtents.y * std::abs(axis.y) +
        halfExtents.z * std::abs(axis.z);
    return minimum > radius + 1e-7f || maximum < -radius - 1e-7f;
}

inline bool TriangleIntersectsBox(
    const Triangle& triangle, Vec3 center, float halfExtent) {
    const Vec3 a = Subtract(triangle.a, center);
    const Vec3 b = Subtract(triangle.b, center);
    const Vec3 c = Subtract(triangle.c, center);
    const Vec3 edges[] = {
        Subtract(b, a), Subtract(c, b), Subtract(a, c)
    };
    const Vec3 half{ halfExtent, halfExtent, halfExtent };
    const Vec3 axes[] = {
        { 1.0f, 0.0f, 0.0f }, { 0.0f, 1.0f, 0.0f }, { 0.0f, 0.0f, 1.0f }
    };
    for (Vec3 axis : axes) {
        if (SeparatedOnAxis(axis, a, b, c, half)) return false;
    }
    for (Vec3 edge : edges) {
        for (Vec3 axis : axes) {
            if (SeparatedOnAxis(Cross(edge, axis), a, b, c, half)) return false;
        }
    }
    return !SeparatedOnAxis(Cross(edges[0], edges[1]), a, b, c, half);
}

inline size_t CellIndex(const Grid& grid, size_t x, size_t y, size_t z) {
    return x + grid.x * (y + grid.y * z);
}

inline size_t CellCoordinate(float value, float minimum, float voxel, size_t count) {
    const float coordinate = std::floor((value - minimum) / voxel);
    if (coordinate <= 0.0f) return 0;
    return std::min(static_cast<size_t>(coordinate), count - 1);
}

inline bool Rasterize(
    std::span<const Triangle> triangles,
    const Bounds& bounds,
    float voxel,
    Grid& grid) {
    const float half = voxel * 0.5f;
    const size_t cellCount = grid.x * grid.y * grid.z;
    grid.occupied.assign(cellCount, 0);
    if (cellCount <= 1'000'000) {
        grid.tightBounds.resize(cellCount);
    } else {
        grid.tightBounds.clear();
    }

    size_t tests = 0;
    for (const Triangle& triangle : triangles) {
        const Vec3 minimum{
            std::min({ triangle.a.x, triangle.b.x, triangle.c.x }),
            std::min({ triangle.a.y, triangle.b.y, triangle.c.y }),
            std::min({ triangle.a.z, triangle.b.z, triangle.c.z })
        };
        const Vec3 maximum{
            std::max({ triangle.a.x, triangle.b.x, triangle.c.x }),
            std::max({ triangle.a.y, triangle.b.y, triangle.c.y }),
            std::max({ triangle.a.z, triangle.b.z, triangle.c.z })
        };
        const size_t minX = CellCoordinate(minimum.x, bounds.minimum.x, voxel, grid.x);
        const size_t maxX = CellCoordinate(maximum.x, bounds.minimum.x, voxel, grid.x);
        const size_t minY = CellCoordinate(minimum.y, bounds.minimum.y, voxel, grid.y);
        const size_t maxY = CellCoordinate(maximum.y, bounds.minimum.y, voxel, grid.y);
        const size_t minZ = CellCoordinate(minimum.z, bounds.minimum.z, voxel, grid.z);
        const size_t maxZ = CellCoordinate(maximum.z, bounds.minimum.z, voxel, grid.z);
        const size_t spanX = maxX - minX + 1;
        const size_t spanY = maxY - minY + 1;
        const size_t spanZ = maxZ - minZ + 1;
        const size_t triangleTests = spanX * spanY * spanZ;
        if (triangleTests > 40'000'000 - tests) return false;
        tests += triangleTests;

        for (size_t z = minZ; z <= maxZ; ++z) {
            for (size_t y = minY; y <= maxY; ++y) {
                for (size_t x = minX; x <= maxX; ++x) {
                    const size_t cell = CellIndex(grid, x, y, z);
                    if (grid.occupied[cell] && grid.tightBounds.empty()) continue;
                    const Vec3 center{
                        bounds.minimum.x + static_cast<float>(x) * voxel + half,
                        bounds.minimum.y + static_cast<float>(y) * voxel + half,
                        bounds.minimum.z + static_cast<float>(z) * voxel + half
                    };
                    if (!TriangleIntersectsBox(triangle, center, half)) continue;
                    grid.occupied[cell] = 1;
                    if (!grid.tightBounds.empty()) {
                        Include(grid.tightBounds[cell], triangle.a);
                        Include(grid.tightBounds[cell], triangle.b);
                        Include(grid.tightBounds[cell], triangle.c);
                    }
                }
            }
        }
    }
    return true;
}

inline void FillEnclosedCells(Grid& grid) {
    std::vector<uint8_t> exterior(grid.occupied.size(), 0);
    std::vector<size_t> frontier;
    frontier.reserve(grid.occupied.size() / 8);

    const auto visit = [&](size_t x, size_t y, size_t z) {
        const size_t cell = CellIndex(grid, x, y, z);
        if (grid.occupied[cell] || exterior[cell]) return;
        exterior[cell] = 1;
        frontier.push_back(cell);
    };

    for (size_t z = 0; z < grid.z; ++z) {
        for (size_t y = 0; y < grid.y; ++y) {
            visit(0, y, z);
            visit(grid.x - 1, y, z);
        }
    }
    for (size_t z = 0; z < grid.z; ++z) {
        for (size_t x = 0; x < grid.x; ++x) {
            visit(x, 0, z);
            visit(x, grid.y - 1, z);
        }
    }
    for (size_t y = 0; y < grid.y; ++y) {
        for (size_t x = 0; x < grid.x; ++x) {
            visit(x, y, 0);
            visit(x, y, grid.z - 1);
        }
    }

    const size_t plane = grid.x * grid.y;
    for (size_t head = 0; head < frontier.size(); ++head) {
        const size_t cell = frontier[head];
        const size_t z = cell / plane;
        const size_t remainder = cell - z * plane;
        const size_t y = remainder / grid.x;
        const size_t x = remainder - y * grid.x;
        if (x > 0) visit(x - 1, y, z);
        if (x + 1 < grid.x) visit(x + 1, y, z);
        if (y > 0) visit(x, y - 1, z);
        if (y + 1 < grid.y) visit(x, y + 1, z);
        if (z > 0) visit(x, y, z - 1);
        if (z + 1 < grid.z) visit(x, y, z + 1);
    }

    for (size_t cell = 0; cell < grid.occupied.size(); ++cell) {
        if (!exterior[cell]) grid.occupied[cell] = 1;
    }
}

inline std::vector<MergedBox> Merge(
    const Grid& grid, const Bounds& bounds, float voxel) {
    std::vector<uint8_t> occupied = grid.occupied;
    std::vector<MergedBox> boxes;
    for (size_t z = 0; z < grid.z; ++z) {
        for (size_t y = 0; y < grid.y; ++y) {
            for (size_t x = 0; x < grid.x; ++x) {
                const size_t cell = CellIndex(grid, x, y, z);
                if (!occupied[cell]) continue;

                size_t width = 1;
                while (x + width < grid.x && occupied[cell + width]) ++width;
                size_t height = 1;
                while (y + height < grid.y) {
                    bool fullRow = true;
                    for (size_t dx = 0; dx < width; ++dx) {
                        if (!occupied[CellIndex(grid, x + dx, y + height, z)]) {
                            fullRow = false;
                            break;
                        }
                    }
                    if (!fullRow) break;
                    ++height;
                }
                size_t depth = 1;
                while (z + depth < grid.z) {
                    bool fullSlab = true;
                    for (size_t dy = 0; dy < height && fullSlab; ++dy) {
                        for (size_t dx = 0; dx < width; ++dx) {
                            if (!occupied[CellIndex(
                                    grid, x + dx, y + dy, z + depth)]) {
                                fullSlab = false;
                                break;
                            }
                        }
                    }
                    if (!fullSlab) break;
                    ++depth;
                }
                for (size_t dz = 0; dz < depth; ++dz) {
                    for (size_t dy = 0; dy < height; ++dy) {
                        for (size_t dx = 0; dx < width; ++dx) {
                            occupied[CellIndex(
                                grid, x + dx, y + dy, z + dz)] = 0;
                        }
                    }
                }

                MergedBox box;
                box.x = x;
                box.y = y;
                box.z = z;
                box.width = width;
                box.height = height;
                box.depth = depth;
                const float minimum[] = {
                    std::max(bounds.minimum.x, bounds.minimum.x + x * voxel),
                    std::max(bounds.minimum.y, bounds.minimum.y + y * voxel),
                    std::max(bounds.minimum.z, bounds.minimum.z + z * voxel)
                };
                const float maximum[] = {
                    std::min(bounds.maximum.x, bounds.minimum.x + (x + width) * voxel),
                    std::min(bounds.maximum.y, bounds.minimum.y + (y + height) * voxel),
                    std::min(bounds.maximum.z, bounds.minimum.z + (z + depth) * voxel)
                };
                for (size_t axis = 0; axis < 3; ++axis) {
                    box.box.minimum[axis] = minimum[axis];
                    box.box.maximum[axis] = maximum[axis];
                }
                boxes.push_back(box);
            }
        }
    }
    return boxes;
}

inline float Clamp(float value, float low, float high) {
    return std::max(low, std::min(high, value));
}

inline std::pair<float, float> PadAxis(
    float minimum, float maximum, float low, float high, float thickness) {
    if (maximum - minimum >= thickness) {
        return { Clamp(minimum, low, high), Clamp(maximum, low, high) };
    }
    const float center = (minimum + maximum) * 0.5f;
    float paddedMinimum = center - thickness * 0.5f;
    float paddedMaximum = center + thickness * 0.5f;
    if (paddedMinimum < low) {
        paddedMaximum += low - paddedMinimum;
        paddedMinimum = low;
    }
    if (paddedMaximum > high) {
        paddedMinimum -= paddedMaximum - high;
        paddedMaximum = high;
    }
    return { Clamp(paddedMinimum, low, high), Clamp(paddedMaximum, low, high) };
}

inline void Tighten(
    const Grid& grid,
    const Bounds& bounds,
    float voxel,
    std::vector<MergedBox>& boxes) {
    const float minThickness = voxel * 0.35f;
    for (MergedBox& merged : boxes) {
        float minimum[3] = {
            std::numeric_limits<float>::max(),
            std::numeric_limits<float>::max(),
            std::numeric_limits<float>::max()
        };
        float maximum[3] = {
            std::numeric_limits<float>::lowest(),
            std::numeric_limits<float>::lowest(),
            std::numeric_limits<float>::lowest()
        };
        if (!grid.tightBounds.empty()) {
            for (size_t axis = 0; axis < 3; ++axis) {
                minimum[axis] = std::numeric_limits<float>::max();
                maximum[axis] = std::numeric_limits<float>::lowest();
            }
            for (size_t z = merged.z; z < merged.z + merged.depth; ++z) {
                for (size_t y = merged.y; y < merged.y + merged.height; ++y) {
                    for (size_t x = merged.x; x < merged.x + merged.width; ++x) {
                        const Bounds& cell = grid.tightBounds[CellIndex(grid, x, y, z)];
                        if (cell.minimum.x > cell.maximum.x) continue;
                        minimum[0] = std::min(minimum[0], cell.minimum.x);
                        minimum[1] = std::min(minimum[1], cell.minimum.y);
                        minimum[2] = std::min(minimum[2], cell.minimum.z);
                        maximum[0] = std::max(maximum[0], cell.maximum.x);
                        maximum[1] = std::max(maximum[1], cell.maximum.y);
                        maximum[2] = std::max(maximum[2], cell.maximum.z);
                    }
                }
            }
            for (size_t axis = 0; axis < 3; ++axis) {
                minimum[axis] = std::max(minimum[axis], merged.box.minimum[axis]);
                maximum[axis] = std::min(maximum[axis], merged.box.maximum[axis]);
            }
            if (maximum[0] <= minimum[0] || maximum[1] <= minimum[1] ||
                maximum[2] <= minimum[2]) {
                minimum[0] = merged.box.minimum[0];
                minimum[1] = merged.box.minimum[1];
                minimum[2] = merged.box.minimum[2];
                maximum[0] = merged.box.maximum[0];
                maximum[1] = merged.box.maximum[1];
                maximum[2] = merged.box.maximum[2];
            }
        } else {
            for (size_t axis = 0; axis < 3; ++axis) {
                minimum[axis] = merged.box.minimum[axis];
                maximum[axis] = merged.box.maximum[axis];
            }
        }

        for (size_t axis = 0; axis < 3; ++axis) {
            const float modelMinimum[] = {
                bounds.minimum.x, bounds.minimum.y, bounds.minimum.z
            };
            const float modelMaximum[] = {
                bounds.maximum.x, bounds.maximum.y, bounds.maximum.z
            };
            const float cellLow = std::max(modelMinimum[axis], merged.box.minimum[axis]);
            const float cellHigh = std::min(modelMaximum[axis], merged.box.maximum[axis]);
            const auto [paddedMinimum, paddedMaximum] = PadAxis(
                minimum[axis], maximum[axis], cellLow, cellHigh, minThickness);
            merged.box.minimum[axis] = std::max(modelMinimum[axis], paddedMinimum);
            merged.box.maximum[axis] = std::min(modelMaximum[axis], paddedMaximum);
        }
    }
}

inline float FitVoxel(const Bounds& bounds, float voxel, size_t maxCells) {
    for (size_t attempt = 0; attempt < 64; ++attempt) {
        const size_t x = std::max<size_t>(1, static_cast<size_t>(
            std::ceil((bounds.maximum.x - bounds.minimum.x) / voxel)));
        const size_t y = std::max<size_t>(1, static_cast<size_t>(
            std::ceil((bounds.maximum.y - bounds.minimum.y) / voxel)));
        const size_t z = std::max<size_t>(1, static_cast<size_t>(
            std::ceil((bounds.maximum.z - bounds.minimum.z) / voxel)));
        if (x <= maxCells / y && x * y <= maxCells / z) return voxel;
        voxel *= 1.25f;
    }
    return voxel;
}

inline gbglb::CollisionBox MakeBoundsBox(const Bounds& bounds) {
    gbglb::CollisionBox box;
    box.minimum[0] = bounds.minimum.x;
    box.minimum[1] = bounds.minimum.y;
    box.minimum[2] = bounds.minimum.z;
    box.maximum[0] = bounds.maximum.x;
    box.maximum[1] = bounds.maximum.y;
    box.maximum[2] = bounds.maximum.z;
    return box;
}

} // namespace detail

inline std::vector<gbglb::CollisionBox> BuildModelCollisionBoxes(
    std::span<const Vec3> vertices,
    std::span<const uint32_t> indices,
    size_t maxBoxes = 900,
    size_t maxCells = 4'000'000,
    size_t maxTriangles = 300'000) {
    if (vertices.empty() || indices.size() < 3) return {};
    if (indices.size() / 3 > maxTriangles) return {};

    std::vector<detail::Triangle> triangles;
    triangles.reserve(indices.size() / 3);
    Bounds bounds;
    for (size_t index = 0; index + 2 < indices.size(); index += 3) {
        if (indices[index] >= vertices.size() ||
            indices[index + 1] >= vertices.size() ||
            indices[index + 2] >= vertices.size()) return {};
        const detail::Triangle triangle{
            vertices[indices[index]],
            vertices[indices[index + 1]],
            vertices[indices[index + 2]]
        };
        if (!std::isfinite(triangle.a.x) || !std::isfinite(triangle.a.y) ||
            !std::isfinite(triangle.a.z) || !std::isfinite(triangle.b.x) ||
            !std::isfinite(triangle.b.y) || !std::isfinite(triangle.b.z) ||
            !std::isfinite(triangle.c.x) || !std::isfinite(triangle.c.y) ||
            !std::isfinite(triangle.c.z)) return {};
        detail::Include(bounds, triangle.a);
        detail::Include(bounds, triangle.b);
        detail::Include(bounds, triangle.c);
        triangles.push_back(triangle);
    }

    const float extent = std::max({
        bounds.maximum.x - bounds.minimum.x,
        bounds.maximum.y - bounds.minimum.y,
        bounds.maximum.z - bounds.minimum.z
    });
    if (!std::isfinite(extent) || extent <= 0.0f) return {};

    float voxel = extent / 128.0f;
    std::vector<gbglb::CollisionBox> best;
    for (size_t attempt = 0; attempt < 6; ++attempt) {
        voxel = detail::FitVoxel(bounds, voxel, maxCells);
        detail::Grid grid;
        grid.x = std::max<size_t>(1, static_cast<size_t>(std::ceil(
            (bounds.maximum.x - bounds.minimum.x) / voxel)));
        grid.y = std::max<size_t>(1, static_cast<size_t>(std::ceil(
            (bounds.maximum.y - bounds.minimum.y) / voxel)));
        grid.z = std::max<size_t>(1, static_cast<size_t>(std::ceil(
            (bounds.maximum.z - bounds.minimum.z) / voxel)));
        if (grid.x > maxCells / grid.y || grid.x * grid.y > maxCells / grid.z) {
            break;
        }
        if (!detail::Rasterize(triangles, bounds, voxel, grid)) {
            voxel *= 1.8f;
            continue;
        }
        detail::FillEnclosedCells(grid);
        std::vector<detail::MergedBox> merged = detail::Merge(grid, bounds, voxel);
        if (merged.empty()) break;
        detail::Tighten(grid, bounds, voxel, merged);

        best.clear();
        best.reserve(merged.size());
        for (const detail::MergedBox& item : merged) {
            const auto& box = item.box;
            if (box.maximum[0] > box.minimum[0] &&
                box.maximum[1] > box.minimum[1] &&
                box.maximum[2] > box.minimum[2]) {
                best.push_back(box);
            }
        }
        if (!best.empty() && best.size() <= maxBoxes) return best;
        voxel *= 1.8f;
    }
    if (!best.empty()) return best;
    return { detail::MakeBoundsBox(bounds) };
}

} // namespace gbcollision
