#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <limits>
#include <memory>
#include <optional>
#include <unordered_map>
#include <utility>
#include <vector>

namespace gbphysics {

struct Vec3 {
    float x = 0.0f;
    float y = 0.0f;
    float z = 0.0f;
};

enum class ColliderShape : uint8_t {
    Box,
    OrientedBox,
    Sphere,
    Capsule,
    Cylinder,
    Cone,
    TriangleMesh
};

struct StaticTriangleMesh {
    std::vector<Vec3> vertices;
    std::vector<uint32_t> indices;
};

struct Aabb {
    Vec3 minimum;
    Vec3 maximum;
    bool ice = false;
    bool wedge = false;
    ColliderShape shape = ColliderShape::Box;
    Vec3 segmentStart{};
    Vec3 segmentEnd{};
    float radius = 0.0f;
    float endRadius = 0.0f;
    Vec3 orientedCenter{};
    std::array<Vec3, 3> orientedAxes{};
    Vec3 orientedHalfExtents{};
    uint64_t entityId = 0;
    Vec3 frameDisplacement{};
    bool dynamicBody = false;
    float mass = 1.0f;
    Vec3 velocity{};
    float restitution = 0.0f;
    float frameRotationY = 0.0f;
    Vec3 frameRotationCenter{};
    Vec3 angularVelocity{};
    Vec3 centerOfMass{};
    bool hasCenterOfMass = false;
    std::shared_ptr<const StaticTriangleMesh> triangleMesh;
    bool dynamicBodiesOnly = false;
    bool playerOnly = false;
    bool cameraIgnore = false;
};

struct BodyImpulse {
    uint64_t bodyEntityId = 0;
    Vec3 impulse{};
    Vec3 angularImpulse{};
    Vec3 contactPoint{};
    Vec3 contactNormal{};
};

inline bool AabbIntersects(const Aabb& left, const Aabb& right) {
    return left.minimum.x < right.maximum.x && left.maximum.x > right.minimum.x &&
        left.minimum.y < right.maximum.y && left.maximum.y > right.minimum.y &&
        left.minimum.z < right.maximum.z && left.maximum.z > right.minimum.z;
}

struct CapsuleContact {
    float penetration = 0.0f;
    Vec3 normal{};
    Vec3 point{};
};

inline std::optional<CapsuleContact> CapsuleSphereContact(
    const Aabb& sphere,
    Vec3 capsuleCenter,
    float capsuleRadius,
    float capsuleHalfHeight) {
    const auto finite = [](Vec3 value) {
        return std::isfinite(value.x) && std::isfinite(value.y) &&
            std::isfinite(value.z);
    };
    if (sphere.shape != ColliderShape::Sphere ||
        !std::isfinite(sphere.radius) || sphere.radius <= 0.0f ||
        !finite(sphere.segmentStart) || !finite(capsuleCenter) ||
        !std::isfinite(capsuleRadius) || capsuleRadius <= 0.0f ||
        !std::isfinite(capsuleHalfHeight) || capsuleHalfHeight < capsuleRadius) {
        return std::nullopt;
    }

    const float segmentHalfLength = capsuleHalfHeight - capsuleRadius;
    const Vec3 closestCapsulePoint{
        capsuleCenter.x,
        std::clamp(
            sphere.segmentStart.y,
            capsuleCenter.y - segmentHalfLength,
            capsuleCenter.y + segmentHalfLength),
        capsuleCenter.z
    };
    const Vec3 offset{
        closestCapsulePoint.x - sphere.segmentStart.x,
        closestCapsulePoint.y - sphere.segmentStart.y,
        closestCapsulePoint.z - sphere.segmentStart.z
    };
    const float distanceSquared =
        offset.x * offset.x + offset.y * offset.y + offset.z * offset.z;
    const float radiusSum = capsuleRadius + sphere.radius;
    if (!std::isfinite(distanceSquared) ||
        !std::isfinite(radiusSum) ||
        distanceSquared >= radiusSum * radiusSum) {
        return std::nullopt;
    }

    const float distance = std::sqrt(distanceSquared);
    const Vec3 normal = distance > 1e-6f
        ? Vec3{ offset.x / distance, offset.y / distance, offset.z / distance }
        : Vec3{ 0.0f, 1.0f, 0.0f };
    const Vec3 capsuleSurfacePoint{
        closestCapsulePoint.x - normal.x * capsuleRadius,
        closestCapsulePoint.y - normal.y * capsuleRadius,
        closestCapsulePoint.z - normal.z * capsuleRadius
    };
    const Vec3 sphereSurfacePoint{
        sphere.segmentStart.x + normal.x * sphere.radius,
        sphere.segmentStart.y + normal.y * sphere.radius,
        sphere.segmentStart.z + normal.z * sphere.radius
    };
    return CapsuleContact{
        radiusSum - distance,
        normal,
        {
            (capsuleSurfacePoint.x + sphereSurfacePoint.x) * 0.5f,
            (capsuleSurfacePoint.y + sphereSurfacePoint.y) * 0.5f,
            (capsuleSurfacePoint.z + sphereSurfacePoint.z) * 0.5f
        }
    };
}

inline std::optional<CapsuleContact> CapsuleOrientedBoxContact(
    const Aabb& box,
    Vec3 capsuleCenter,
    float capsuleRadius,
    float capsuleHalfHeight) {
    if (box.shape != ColliderShape::OrientedBox ||
        !std::isfinite(capsuleRadius) || capsuleRadius <= 0.0f ||
        !std::isfinite(capsuleHalfHeight) || capsuleHalfHeight < capsuleRadius) {
        return std::nullopt;
    }

    const float segmentHalfLength = capsuleHalfHeight - capsuleRadius;
    const Vec3 segmentStart{
        capsuleCenter.x,
        capsuleCenter.y - segmentHalfLength,
        capsuleCenter.z
    };
    const Vec3 segmentEnd{
        capsuleCenter.x,
        capsuleCenter.y + segmentHalfLength,
        capsuleCenter.z
    };
    const Vec3 halfExtents = box.orientedHalfExtents;
    const auto evaluate = [&](
        float parameter, Vec3* normal, float* penetration, Vec3* closestPoint) {
        const Vec3 point{
            segmentStart.x + (segmentEnd.x - segmentStart.x) * parameter,
            segmentStart.y + (segmentEnd.y - segmentStart.y) * parameter,
            segmentStart.z + (segmentEnd.z - segmentStart.z) * parameter
        };
        const Vec3 offset{
            point.x - box.orientedCenter.x,
            point.y - box.orientedCenter.y,
            point.z - box.orientedCenter.z
        };
        const std::array<float, 3> extents{
            halfExtents.x, halfExtents.y, halfExtents.z
        };
        std::array<float, 3> coordinates{};
        std::array<float, 3> closest{};
        float distanceSquared = 0.0f;
        Vec3 boxPoint = box.orientedCenter;
        for (size_t axis = 0; axis < box.orientedAxes.size(); ++axis) {
            const Vec3& direction = box.orientedAxes[axis];
            coordinates[axis] =
                offset.x * direction.x + offset.y * direction.y + offset.z * direction.z;
            closest[axis] = std::clamp(coordinates[axis], -extents[axis], extents[axis]);
            const float distance = coordinates[axis] - closest[axis];
            distanceSquared += distance * distance;
            boxPoint.x += direction.x * closest[axis];
            boxPoint.y += direction.y * closest[axis];
            boxPoint.z += direction.z * closest[axis];
        }

        const float distance = std::sqrt(distanceSquared);
        if (distance > 1e-6f) {
            if (normal) {
                Vec3 separation{};
                for (size_t axis = 0; axis < box.orientedAxes.size(); ++axis) {
                    const float distanceAlongAxis = coordinates[axis] - closest[axis];
                    separation.x += box.orientedAxes[axis].x * distanceAlongAxis;
                    separation.y += box.orientedAxes[axis].y * distanceAlongAxis;
                    separation.z += box.orientedAxes[axis].z * distanceAlongAxis;
                }
                *normal = {
                    separation.x / distance,
                    separation.y / distance,
                    separation.z / distance
                };
            }
            if (closestPoint) *closestPoint = boxPoint;
            *penetration = capsuleRadius - distance;
            return distanceSquared;
        }

        size_t nearestFace = 0;
        float nearestGap = extents[0] - std::abs(coordinates[0]);
        for (size_t axis = 1; axis < box.orientedAxes.size(); ++axis) {
            const float gap = extents[axis] - std::abs(coordinates[axis]);
            if (gap < nearestGap) {
                nearestGap = gap;
                nearestFace = axis;
            }
        }
        if (normal) {
            const float sign = coordinates[nearestFace] < 0.0f ? -1.0f : 1.0f;
            const Vec3& direction = box.orientedAxes[nearestFace];
            *normal = { direction.x * sign, direction.y * sign, direction.z * sign };
        }
        closest[nearestFace] = coordinates[nearestFace] < 0.0f
            ? -extents[nearestFace] : extents[nearestFace];
        boxPoint = box.orientedCenter;
        for (size_t axis = 0; axis < box.orientedAxes.size(); ++axis) {
            boxPoint.x += box.orientedAxes[axis].x * closest[axis];
            boxPoint.y += box.orientedAxes[axis].y * closest[axis];
            boxPoint.z += box.orientedAxes[axis].z * closest[axis];
        }
        if (closestPoint) *closestPoint = boxPoint;
        *penetration = capsuleRadius + nearestGap;
        return 0.0f;
    };

    float low = 0.0f;
    float high = 1.0f;
    for (int iteration = 0; iteration < 24; ++iteration) {
        const float left = (2.0f * low + high) / 3.0f;
        const float right = (low + 2.0f * high) / 3.0f;
        float leftPenetration = 0.0f;
        float rightPenetration = 0.0f;
        const float leftDistance = evaluate(left, nullptr, &leftPenetration, nullptr);
        const float rightDistance = evaluate(right, nullptr, &rightPenetration, nullptr);
        if (leftDistance < rightDistance) high = right;
        else low = left;
    }

    float parameter = (low + high) * 0.5f;
    float penetration = 0.0f;
    Vec3 normal{};
    Vec3 closestBoxPoint{};
    float distanceSquared = evaluate(
        parameter, &normal, &penetration, &closestBoxPoint);
    for (float endpoint : { 0.0f, 1.0f }) {
        float endpointPenetration = 0.0f;
        const float endpointDistance =
            evaluate(endpoint, nullptr, &endpointPenetration, nullptr);
        if (endpointDistance < distanceSquared) {
            parameter = endpoint;
            distanceSquared = endpointDistance;
            penetration = endpointPenetration;
        }
    }
    if (parameter == 0.0f || parameter == 1.0f) {
        evaluate(parameter, &normal, &penetration, &closestBoxPoint);
    }
    if (!std::isfinite(penetration) || penetration <= 0.0f) return std::nullopt;
    const Vec3 linePoint{
        segmentStart.x + (segmentEnd.x - segmentStart.x) * parameter,
        segmentStart.y + (segmentEnd.y - segmentStart.y) * parameter,
        segmentStart.z + (segmentEnd.z - segmentStart.z) * parameter
    };
    const Vec3 capsulePoint{
        linePoint.x - normal.x * capsuleRadius,
        linePoint.y - normal.y * capsuleRadius,
        linePoint.z - normal.z * capsuleRadius
    };
    return CapsuleContact{
        penetration,
        normal,
        {
            (closestBoxPoint.x + capsulePoint.x) * 0.5f,
            (closestBoxPoint.y + capsulePoint.y) * 0.5f,
            (closestBoxPoint.z + capsulePoint.z) * 0.5f
        }
    };
}

struct TerrainSurface {
    uint32_t resolution = 0;
    std::vector<float> heights;
    std::vector<Vec3> worldVertices;
    Vec3 origin;
    Vec3 axisU;
    Vec3 axisV;
    Vec3 axisHeight;
};

inline std::optional<Vec3> TerrainCenter(const TerrainSurface& terrain) {
    if (terrain.resolution == 0 || terrain.worldVertices.size() !=
        static_cast<size_t>(terrain.resolution) * terrain.resolution) return std::nullopt;
    if (terrain.resolution % 2 == 1) {
        const uint32_t center = terrain.resolution / 2;
        return terrain.worldVertices[
            static_cast<size_t>(center) * terrain.resolution + center];
    }

    const uint32_t cell = terrain.resolution / 2 - 1;
    const size_t topLeft = static_cast<size_t>(cell) * terrain.resolution + cell;
    const Vec3& topRight = terrain.worldVertices[topLeft + 1];
    const Vec3& bottomLeft = terrain.worldVertices[topLeft + terrain.resolution];
    return Vec3{
        (topRight.x + bottomLeft.x) * 0.5f,
        (topRight.y + bottomLeft.y) * 0.5f,
        (topRight.z + bottomLeft.z) * 0.5f
    };
}

inline std::optional<Vec3> FindTerrainSpawn(
    const TerrainSurface& terrain,
    float halfWidth,
    float minimumUp = 0.5f) {
    if (terrain.resolution < 3 || terrain.worldVertices.size() !=
        static_cast<size_t>(terrain.resolution) * terrain.resolution ||
        !std::isfinite(halfWidth) || halfWidth < 0.0f) return std::nullopt;

    const float horizontalU = std::hypot(terrain.axisU.x, terrain.axisU.z);
    const float horizontalV = std::hypot(terrain.axisV.x, terrain.axisV.z);
    const float horizontalArea = std::abs(
        terrain.axisU.x * terrain.axisV.z - terrain.axisU.z * terrain.axisV.x);
    if (!std::isfinite(horizontalArea) || horizontalArea <= 1e-7f) return std::nullopt;
    const float marginDistanceU = horizontalArea / horizontalV;
    const float marginDistanceV = horizontalArea / horizontalU;
    const float sampleScale = static_cast<float>(terrain.resolution - 1);
    const auto sampleMargin = [&](float perpendicularDistance) {
        if (!std::isfinite(perpendicularDistance) || perpendicularDistance <= 0.0f) {
            return terrain.resolution;
        }
        const float samples = std::ceil(halfWidth * sampleScale / perpendicularDistance);
        if (!std::isfinite(samples) || samples >= static_cast<float>(terrain.resolution)) {
            return terrain.resolution;
        }
        return std::max(1U, static_cast<uint32_t>(samples));
    };
    const uint32_t marginU = sampleMargin(marginDistanceU);
    const uint32_t marginV = sampleMargin(marginDistanceV);
    if (marginU * 2 >= terrain.resolution || marginV * 2 >= terrain.resolution) {
        return std::nullopt;
    }

    const uint32_t center = terrain.resolution / 2;
    std::optional<Vec3> bestPosition;
    float bestScore = -std::numeric_limits<float>::infinity();
    for (uint32_t z = marginV; z < terrain.resolution - marginV; ++z) {
        for (uint32_t x = marginU; x < terrain.resolution - marginU; ++x) {
            const size_t index = static_cast<size_t>(z) * terrain.resolution + x;
            const Vec3& left = terrain.worldVertices[index - 1];
            const Vec3& right = terrain.worldVertices[index + 1];
            const Vec3& back = terrain.worldVertices[index - terrain.resolution];
            const Vec3& front = terrain.worldVertices[index + terrain.resolution];
            const Vec3 tangentX{
                right.x - left.x, right.y - left.y, right.z - left.z
            };
            const Vec3 tangentZ{
                front.x - back.x, front.y - back.y, front.z - back.z
            };
            const float normalX =
                tangentZ.y * tangentX.z - tangentZ.z * tangentX.y;
            const float normalY =
                tangentZ.z * tangentX.x - tangentZ.x * tangentX.z;
            const float normalZ =
                tangentZ.x * tangentX.y - tangentZ.y * tangentX.x;
            const float normalLength = std::sqrt(
                normalX * normalX + normalY * normalY + normalZ * normalZ);
            if (!std::isfinite(normalLength) || normalLength < 1e-6f) continue;
            const float up = normalY / normalLength;
            if (up < minimumUp) continue;
            const float centerDistance =
                std::abs(static_cast<float>(x) - static_cast<float>(center)) +
                std::abs(static_cast<float>(z) - static_cast<float>(center));
            const float score = up - centerDistance * 1e-5f;
            if (score > bestScore) {
                bestScore = score;
                bestPosition = terrain.worldVertices[index];
            }
        }
    }
    return bestPosition;
}

struct Input {
    float moveX = 0.0f;
    float moveZ = 0.0f;
    float cameraYaw = 0.0f;
    bool jump = false;
    bool sprint = false;
    bool firstPerson = false;
};

class CollisionWorld {
public:
    explicit CollisionWorld(float cellSize = 8.0f) : cellSize_(cellSize) {}

    void Rebuild(std::vector<Aabb> colliders, std::vector<TerrainSurface> terrain = {}) {
        colliders_ = std::move(colliders);
        terrain_ = std::move(terrain);
        cells_.clear();
        largeColliders_.clear();
        largeColliderTree_.clear();
        colliderIndicesById_.clear();
        movingColliderIndices_.clear();
        for (size_t index = 0; index < colliders_.size(); ++index) {
            Insert(index, colliders_[index]);
            const Vec3& displacement = colliders_[index].frameDisplacement;
            if (displacement.x != 0.0f || displacement.y != 0.0f ||
                displacement.z != 0.0f || colliders_[index].frameRotationY != 0.0f) {
                movingColliderIndices_.push_back(index);
            }
        }
        if (!largeColliders_.empty()) {
            largeColliderTree_.reserve(largeColliders_.size() * 2);
            BuildLargeColliderTree(0, largeColliders_.size());
        }
        colliderIndicesById_.reserve(colliders_.size());
        for (size_t index = 0; index < colliders_.size(); ++index) {
            if (colliders_[index].entityId != 0) {
                colliderIndicesById_.emplace(colliders_[index].entityId, index);
            }
        }
        seen_.assign(colliders_.size(), 0);
        version_ = 0;
        if (++revision_ == 0) revision_ = 1;
    }

    const std::vector<Aabb>& Colliders() const { return colliders_; }
    const std::vector<TerrainSurface>& TerrainSurfaces() const { return terrain_; }
    size_t TerrainCount() const { return terrain_.size(); }
    uint64_t Revision() const { return revision_; }

    void ClearFrameDisplacements() {
        for (size_t index : movingColliderIndices_) {
            colliders_[index].frameDisplacement = {};
            colliders_[index].frameRotationY = 0.0f;
            colliders_[index].frameRotationCenter = {};
        }
        movingColliderIndices_.clear();
    }

    bool SetFrameDisplacement(uint64_t entityId, Vec3 displacement) {
        if (entityId == 0 || !std::isfinite(displacement.x) ||
            !std::isfinite(displacement.y) || !std::isfinite(displacement.z)) return false;
        const auto found = colliderIndicesById_.find(entityId);
        if (found == colliderIndicesById_.end()) return false;
        Aabb& collider = colliders_[found->second];
        if (collider.frameDisplacement.x == 0.0f &&
            collider.frameDisplacement.y == 0.0f &&
            collider.frameDisplacement.z == 0.0f &&
            collider.frameRotationY == 0.0f &&
            (displacement.x != 0.0f || displacement.y != 0.0f || displacement.z != 0.0f)) {
            movingColliderIndices_.push_back(found->second);
        }
        collider.frameDisplacement = displacement;
        return true;
    }

    bool SetFrameRotationY(uint64_t entityId, Vec3 previousCenter, float deltaRadians) {
        if (entityId == 0 || !std::isfinite(previousCenter.x) ||
            !std::isfinite(previousCenter.y) || !std::isfinite(previousCenter.z) ||
            !std::isfinite(deltaRadians)) return false;
        const auto found = colliderIndicesById_.find(entityId);
        if (found == colliderIndicesById_.end()) return false;
        Aabb& collider = colliders_[found->second];
        const float wrappedDelta = std::remainder(deltaRadians, 6.28318530717958647692f);
        if (collider.frameDisplacement.x == 0.0f &&
            collider.frameDisplacement.y == 0.0f &&
            collider.frameDisplacement.z == 0.0f &&
            collider.frameRotationY == 0.0f && wrappedDelta != 0.0f) {
            movingColliderIndices_.push_back(found->second);
        }
        collider.frameRotationCenter = previousCenter;
        collider.frameRotationY = wrappedDelta;
        return true;
    }

    const Aabb* FindCollider(uint64_t entityId) const {
        const auto found = colliderIndicesById_.find(entityId);
        return found == colliderIndicesById_.end() ? nullptr : &colliders_[found->second];
    }

    bool SetDynamicBodyVelocity(uint64_t entityId, Vec3 velocity) {
        if (!std::isfinite(velocity.x) || !std::isfinite(velocity.y) ||
            !std::isfinite(velocity.z)) return false;
        const auto found = colliderIndicesById_.find(entityId);
        if (found == colliderIndicesById_.end()) return false;
        Aabb& collider = colliders_[found->second];
        if (!collider.dynamicBody) return false;
        collider.velocity = velocity;
        return true;
    }

    void QueryColliders(const Aabb& bounds, std::vector<const Aabb*>& output) const {
        output.clear();
        if (++version_ == 0) {
            std::fill(seen_.begin(), seen_.end(), 0);
            version_ = 1;
        }
        const int32_t minX = ClampCell(bounds.minimum.x, cellSize_);
        const int32_t minY = ClampCell(bounds.minimum.y, cellSize_);
        const int32_t minZ = ClampCell(bounds.minimum.z, cellSize_);
        const int32_t maxX = ClampCell(bounds.maximum.x, cellSize_);
        const int32_t maxY = ClampCell(bounds.maximum.y, cellSize_);
        const int32_t maxZ = ClampCell(bounds.maximum.z, cellSize_);
        const auto append = [&](size_t index) {
            if (seen_[index] == version_) return;
            seen_[index] = version_;
            output.push_back(&colliders_[index]);
        };
        if (!largeColliderTree_.empty()) {
            QueryLargeColliderTree(0, bounds, output);
        }
        for (int32_t x = minX; x <= maxX; ++x) {
            for (int32_t y = minY; y <= maxY; ++y) {
                for (int32_t z = minZ; z <= maxZ; ++z) {
                    const auto cell = cells_.find({ x, y, z });
                    if (cell == cells_.end()) continue;
                    for (size_t index : cell->second) append(index);
                }
            }
        }
    }

    bool SampleTerrainHeight(float worldX, float worldZ, float& worldY) const {
        bool found = false;
        for (const TerrainSurface& terrain : terrain_) {
            float height = 0.0f;
            if (SampleHeight(terrain, worldX, worldZ, height) &&
                (!found || height > worldY)) {
                worldY = height;
                found = true;
            }
        }
        return found;
    }

private:
    friend class PlayerController;

    static float SampleLocalHeight(
        const TerrainSurface& terrain,
        float gridX,
        float gridZ) {
        const uint32_t x = std::min(static_cast<uint32_t>(gridX), terrain.resolution - 2);
        const uint32_t z = std::min(static_cast<uint32_t>(gridZ), terrain.resolution - 2);
        const float fx = gridX - static_cast<float>(x);
        const float fz = gridZ - static_cast<float>(z);
        const size_t topLeft = static_cast<size_t>(z) * terrain.resolution + x;
        const float a = terrain.heights[topLeft];
        const float b = terrain.heights[topLeft + terrain.resolution];
        const float c = terrain.heights[topLeft + 1];
        const float d = terrain.heights[topLeft + terrain.resolution + 1];
        if (fx + fz <= 1.0f) {
            return a * (1.0f - fx - fz) + c * fx + b * fz;
        }
        return c * (1.0f - fz) + b * (1.0f - fx) + d * (fx + fz - 1.0f);
    }

    static bool SampleHeight(const TerrainSurface& terrain, float worldX, float worldZ, float& worldY) {
        if (terrain.resolution < 2 || terrain.heights.size() !=
            static_cast<size_t>(terrain.resolution) * terrain.resolution ||
            terrain.worldVertices.size() != terrain.heights.size()) return false;
        float u = 0.0f;
        float v = 0.0f;
        const float baseDeterminant =
            terrain.axisU.x * terrain.axisV.z - terrain.axisU.z * terrain.axisV.x;
        if (std::abs(baseDeterminant) < 1e-7f) return false;
        const float baseX = worldX - terrain.origin.x;
        const float baseZ = worldZ - terrain.origin.z;
        u = (baseX * terrain.axisV.z - baseZ * terrain.axisV.x) / baseDeterminant;
        v = (terrain.axisU.x * baseZ - terrain.axisU.z * baseX) / baseDeterminant;
        const float samplesPerAxis = static_cast<float>(terrain.resolution - 1);
        const float coordinateScale = std::max({
            1.0f, std::abs(worldX), std::abs(worldZ),
            std::abs(terrain.origin.x), std::abs(terrain.origin.z)
        });
        const float coordinateTolerance =
            std::numeric_limits<float>::epsilon() * 8.0f * coordinateScale;
        for (int iteration = 0; iteration < 32; ++iteration) {
            if (!std::isfinite(u) || !std::isfinite(v)) return false;
            u = std::clamp(u, 0.0f, 1.0f);
            v = std::clamp(v, 0.0f, 1.0f);
            const float localHeight = SampleLocalHeight(
                terrain, u * samplesPerAxis, v * samplesPerAxis);
            const float adjustedX = worldX - terrain.origin.x -
                terrain.axisHeight.x * localHeight;
            const float adjustedZ = worldZ - terrain.origin.z -
                terrain.axisHeight.z * localHeight;
            const float targetU =
                (adjustedX * terrain.axisV.z - adjustedZ * terrain.axisV.x) /
                baseDeterminant;
            const float targetV =
                (terrain.axisU.x * adjustedZ - terrain.axisU.z * adjustedX) /
                baseDeterminant;
            if (!std::isfinite(targetU) || !std::isfinite(targetV)) return false;
            const float nextU = std::clamp(targetU, 0.0f, 1.0f);
            const float nextV = std::clamp(targetV, 0.0f, 1.0f);
            if (std::abs(nextU - u) + std::abs(nextV - v) < 1e-7f) {
                u = nextU;
                v = nextV;
                break;
            }
            u = (u + nextU) * 0.5f;
            v = (v + nextV) * 0.5f;
        }

        if (!std::isfinite(u) || !std::isfinite(v)) return false;
        u = std::clamp(u, 0.0f, 1.0f);
        v = std::clamp(v, 0.0f, 1.0f);
        const float localHeight = SampleLocalHeight(
            terrain, u * samplesPerAxis, v * samplesPerAxis);
        const float projectedX = terrain.origin.x + terrain.axisU.x * u +
            terrain.axisV.x * v + terrain.axisHeight.x * localHeight;
        const float projectedZ = terrain.origin.z + terrain.axisU.z * u +
            terrain.axisV.z * v + terrain.axisHeight.z * localHeight;
        if (std::hypot(worldX - projectedX, worldZ - projectedZ) >
            coordinateTolerance) return false;

        const float gridX = u * static_cast<float>(terrain.resolution - 1);
        const float gridZ = v * static_cast<float>(terrain.resolution - 1);
        const uint32_t x = std::min(static_cast<uint32_t>(gridX), terrain.resolution - 2);
        const uint32_t z = std::min(static_cast<uint32_t>(gridZ), terrain.resolution - 2);
        const float fx = gridX - static_cast<float>(x);
        const float fz = gridZ - static_cast<float>(z);
        const size_t topLeft = static_cast<size_t>(z) * terrain.resolution + x;
        const Vec3& a = terrain.worldVertices[topLeft];
        const Vec3& b = terrain.worldVertices[topLeft + terrain.resolution];
        const Vec3& c = terrain.worldVertices[topLeft + 1];
        const Vec3& d = terrain.worldVertices[topLeft + terrain.resolution + 1];
        worldY = fx + fz <= 1.0f
            ? a.y * (1.0f - fx - fz) + c.y * fx + b.y * fz
            : c.y * (1.0f - fz) + b.y * (1.0f - fx) + d.y * (fx + fz - 1.0f);
        return true;
    }

    struct Cell {
        int32_t x;
        int32_t y;
        int32_t z;

        bool operator==(const Cell& other) const {
            return x == other.x && y == other.y && z == other.z;
        }
    };

    struct CellHash {
        size_t operator()(const Cell& cell) const {
            size_t hash = static_cast<uint32_t>(cell.x);
            hash ^= static_cast<size_t>(static_cast<uint32_t>(cell.y)) + 0x9e3779b9 + (hash << 6) + (hash >> 2);
            hash ^= static_cast<size_t>(static_cast<uint32_t>(cell.z)) + 0x9e3779b9 + (hash << 6) + (hash >> 2);
            return hash;
        }
    };

    struct LargeColliderNode {
        Aabb bounds{};
        size_t begin = 0;
        size_t count = 0;
        size_t left = 0;
        size_t right = 0;
    };

    static bool BoundsOverlapOrTouch(const Aabb& left, const Aabb& right) {
        return left.maximum.x >= right.minimum.x &&
            left.minimum.x <= right.maximum.x &&
            left.maximum.y >= right.minimum.y &&
            left.minimum.y <= right.maximum.y &&
            left.maximum.z >= right.minimum.z &&
            left.minimum.z <= right.maximum.z;
    }

    static float Component(Vec3 value, size_t axis) {
        return axis == 0 ? value.x : axis == 1 ? value.y : value.z;
    }

    size_t BuildLargeColliderTree(size_t begin, size_t count) {
        Aabb bounds{
            { std::numeric_limits<float>::max(),
              std::numeric_limits<float>::max(),
              std::numeric_limits<float>::max() },
            { std::numeric_limits<float>::lowest(),
              std::numeric_limits<float>::lowest(),
              std::numeric_limits<float>::lowest() }
        };
        for (size_t offset = begin; offset < begin + count; ++offset) {
            const Aabb& collider = colliders_[largeColliders_[offset]];
            bounds.minimum.x = std::min(bounds.minimum.x, collider.minimum.x);
            bounds.minimum.y = std::min(bounds.minimum.y, collider.minimum.y);
            bounds.minimum.z = std::min(bounds.minimum.z, collider.minimum.z);
            bounds.maximum.x = std::max(bounds.maximum.x, collider.maximum.x);
            bounds.maximum.y = std::max(bounds.maximum.y, collider.maximum.y);
            bounds.maximum.z = std::max(bounds.maximum.z, collider.maximum.z);
        }

        const size_t nodeIndex = largeColliderTree_.size();
        largeColliderTree_.push_back({ bounds, begin, count, 0, 0 });
        constexpr size_t leafCapacity = 8;
        if (count <= leafCapacity) return nodeIndex;

        const Vec3 extent{
            bounds.maximum.x - bounds.minimum.x,
            bounds.maximum.y - bounds.minimum.y,
            bounds.maximum.z - bounds.minimum.z
        };
        size_t splitAxis = 0;
        if (extent.y > extent.x && extent.y >= extent.z) splitAxis = 1;
        else if (extent.z > extent.x && extent.z > extent.y) splitAxis = 2;
        const size_t middle = begin + count / 2;
        std::nth_element(
            largeColliders_.begin() + begin,
            largeColliders_.begin() + middle,
            largeColliders_.begin() + begin + count,
            [&](size_t left, size_t right) {
                const Aabb& leftBounds = colliders_[left];
                const Aabb& rightBounds = colliders_[right];
                const double leftCenter =
                    (static_cast<double>(Component(leftBounds.minimum, splitAxis)) +
                     Component(leftBounds.maximum, splitAxis)) * 0.5;
                const double rightCenter =
                    (static_cast<double>(Component(rightBounds.minimum, splitAxis)) +
                     Component(rightBounds.maximum, splitAxis)) * 0.5;
                return leftCenter < rightCenter;
            });
        const size_t left = BuildLargeColliderTree(begin, middle - begin);
        const size_t right = BuildLargeColliderTree(middle, begin + count - middle);
        largeColliderTree_[nodeIndex].left = left;
        largeColliderTree_[nodeIndex].right = right;
        largeColliderTree_[nodeIndex].count = 0;
        return nodeIndex;
    }

    void QueryLargeColliderTree(size_t nodeIndex, const Aabb& bounds,
        std::vector<const Aabb*>& output) const {
        const LargeColliderNode& node = largeColliderTree_[nodeIndex];
        if (!BoundsOverlapOrTouch(node.bounds, bounds)) return;
        if (node.count > 0) {
            for (size_t offset = node.begin; offset < node.begin + node.count; ++offset) {
                const size_t index = largeColliders_[offset];
                const Aabb& collider = colliders_[index];
                if (!BoundsOverlapOrTouch(collider, bounds) ||
                    seen_[index] == version_) continue;
                seen_[index] = version_;
                output.push_back(&collider);
            }
            return;
        }
        QueryLargeColliderTree(node.left, bounds, output);
        QueryLargeColliderTree(node.right, bounds, output);
    }

    static int32_t ClampCell(float value, float cellSize) {
        const double cell = std::floor(static_cast<double>(value) / cellSize);
        return static_cast<int32_t>(std::clamp(cell, -1048576.0, 1048576.0));
    }

    void Insert(size_t index, const Aabb& bounds) {
        const int32_t minX = ClampCell(bounds.minimum.x, cellSize_);
        const int32_t minY = ClampCell(bounds.minimum.y, cellSize_);
        const int32_t minZ = ClampCell(bounds.minimum.z, cellSize_);
        const int32_t maxX = ClampCell(bounds.maximum.x, cellSize_);
        const int32_t maxY = ClampCell(bounds.maximum.y, cellSize_);
        const int32_t maxZ = ClampCell(bounds.maximum.z, cellSize_);
        const uint64_t cellCount = static_cast<uint64_t>(maxX - minX + 1) *
            static_cast<uint64_t>(maxY - minY + 1) *
            static_cast<uint64_t>(maxZ - minZ + 1);
        if (cellCount > 4096) {
            largeColliders_.push_back(index);
            return;
        }
        for (int32_t x = minX; x <= maxX; ++x) {
            for (int32_t y = minY; y <= maxY; ++y) {
                for (int32_t z = minZ; z <= maxZ; ++z) {
                    cells_[{ x, y, z }].push_back(index);
                }
            }
        }
    }

    float cellSize_;
    std::vector<Aabb> colliders_;
    std::vector<TerrainSurface> terrain_;
    std::unordered_map<uint64_t, size_t> colliderIndicesById_;
    std::vector<size_t> movingColliderIndices_;
    std::unordered_map<Cell, std::vector<size_t>, CellHash> cells_;
    std::vector<size_t> largeColliders_;
    std::vector<LargeColliderNode> largeColliderTree_;
    mutable std::vector<uint32_t> seen_;
    mutable uint32_t version_ = 0;
    uint64_t revision_ = 0;
};

class PlayerController {
public:
    Vec3 position{};
    Vec3 velocity{};
    float facing = 0.0f;
    bool grounded = false;

    void Reset(Vec3 spawnPosition) {
        position = spawnPosition;
        velocity = {};
        facing = 0.0f;
        grounded = false;
        groundColliderId_ = 0;
        groundedOnIce_ = false;
        coyoteTime_ = 0.0f;
        jumpBuffer_ = 0.0f;
        bodyImpulses_.clear();
        dynamicWorld_ = nullptr;
    }

    void Update(
        float delta,
        const Input& input,
        CollisionWorld& world,
        std::optional<float> waterSurface = std::nullopt,
        const CollisionWorld* dynamicWorld = nullptr) {
        bodyImpulses_.clear();
        if (!std::isfinite(delta) || delta <= 0.0f ||
            !std::isfinite(input.moveX) || !std::isfinite(input.moveZ) ||
            !std::isfinite(input.cameraYaw)) return;
        dynamicWorld_ = dynamicWorld;
        delta = std::min(delta, 0.05f);
        const bool wasGrounded = grounded;
        const bool wasGroundedOnIce = groundedOnIce_;
        Vec3 supportDisplacement{};
        Vec3 inheritedPlatformVelocity{};
        float supportRotationY = 0.0f;
        Vec3 supportRotationCenter{};
        const uint64_t previousGroundColliderId = groundColliderId_;
        if (wasGrounded && previousGroundColliderId != 0) {
            const Aabb* support = world.FindCollider(previousGroundColliderId);
            if (!support && dynamicWorld_) {
                support = dynamicWorld_->FindCollider(previousGroundColliderId);
            }
            if (support) {
                supportDisplacement = support->frameDisplacement;
                supportRotationY = support->frameRotationY;
                supportRotationCenter = support->frameRotationCenter;
                if (support->dynamicBody) {
                    const float displacementLength = std::sqrt(
                        supportDisplacement.x * supportDisplacement.x +
                        supportDisplacement.y * supportDisplacement.y +
                        supportDisplacement.z * supportDisplacement.z);
                    const float expectedDistance = std::sqrt(
                        support->velocity.x * support->velocity.x +
                        support->velocity.y * support->velocity.y +
                        support->velocity.z * support->velocity.z) * delta;
                    const float displacementTolerance =
                        std::max(0.2f, expectedDistance * 0.5f);
                    if (displacementLength > expectedDistance + displacementTolerance) {
                        supportDisplacement = {};
                    }
                }
            }
        }
        if (supportRotationY != 0.0f) {
            const float offsetX = position.x - supportRotationCenter.x;
            const float offsetZ = position.z - supportRotationCenter.z;
            const float cosine = std::cos(supportRotationY);
            const float sine = std::sin(supportRotationY);
            supportDisplacement.x += cosine * offsetX + sine * offsetZ - offsetX;
            supportDisplacement.z += -sine * offsetX + cosine * offsetZ - offsetZ;
        }
        const float supportDistanceSquared =
            supportDisplacement.x * supportDisplacement.x +
            supportDisplacement.y * supportDisplacement.y +
            supportDisplacement.z * supportDisplacement.z;
        if (supportDistanceSquared > kMaxSupportDisplacement * kMaxSupportDisplacement) {
            supportDisplacement = {};
        }
        groundColliderId_ = 0;
        groundedOnIce_ = false;
        if (supportDisplacement.x != 0.0f || supportDisplacement.y != 0.0f ||
            supportDisplacement.z != 0.0f) {
            const Vec3 start = position;
            Query(world, {
                { std::min(position.x, position.x + supportDisplacement.x) - kHalfWidth - 0.01f,
                  std::min(position.y, position.y + supportDisplacement.y) - kHalfHeight - 0.01f,
                  std::min(position.z, position.z + supportDisplacement.z) - kHalfWidth - 0.01f },
                { std::max(position.x, position.x + supportDisplacement.x) + kHalfWidth + 0.01f,
                  std::max(position.y, position.y + supportDisplacement.y) + kHalfHeight + 0.01f,
                  std::max(position.z, position.z + supportDisplacement.z) + kHalfWidth + 0.01f }
            });
            grounded = false;
            MoveAxis(0, supportDisplacement.x, world, wasGrounded, previousGroundColliderId);
            MoveAxis(2, supportDisplacement.z, world, wasGrounded, previousGroundColliderId);
            MoveAxis(1, supportDisplacement.y, world, wasGrounded, previousGroundColliderId);
            supportDisplacement = {
                position.x - start.x,
                position.y - start.y,
                position.z - start.z
            };
        }
        if (input.jump) jumpBuffer_ = kJumpBuffer;

        float moveX = std::clamp(input.moveX, -1.0f, 1.0f);
        float moveZ = std::clamp(input.moveZ, -1.0f, 1.0f);
        const float inputLength = std::sqrt(moveX * moveX + moveZ * moveZ);
        if (inputLength > 1.0f) {
            moveX /= inputLength;
            moveZ /= inputLength;
        }

        const float sinYaw = std::sin(input.cameraYaw);
        const float cosYaw = std::cos(input.cameraYaw);
        const float worldX = moveX * cosYaw + moveZ * sinYaw;
        const float worldZ = -moveX * sinYaw + moveZ * cosYaw;
        const bool moving = moveX != 0.0f || moveZ != 0.0f;
        const float walkSpeed = kWalkSpeed * (input.sprint ? kSprintMultiplier : 1.0f);

        if (wasGrounded) {
            if (wasGroundedOnIce) {
                const float acceleration = 1.0f - std::pow(0.0001f, delta / kIceAcceleration);
                const float friction = 1.0f - std::pow(0.0001f, delta / kIceFriction);
                velocity.x += (worldX * walkSpeed - velocity.x) * acceleration;
                velocity.z += (worldZ * walkSpeed - velocity.z) * acceleration;
                velocity.x -= velocity.x * friction;
                velocity.z -= velocity.z * friction;
            } else if (moving) {
                velocity.x = worldX * walkSpeed;
                velocity.z = worldZ * walkSpeed;
            } else {
                const float blend = 1.0f - std::pow(0.0001f, delta / kGroundStopping);
                velocity.x -= velocity.x * blend;
                velocity.z -= velocity.z * blend;
                if (std::abs(velocity.x) < 0.01f) velocity.x = 0.0f;
                if (std::abs(velocity.z) < 0.01f) velocity.z = 0.0f;
            }
        } else if (moving) {
            const float blend = 1.0f - std::pow(0.0001f, delta / kAirResponse);
            velocity.x += (worldX * walkSpeed - velocity.x) * blend;
            velocity.z += (worldZ * walkSpeed - velocity.z) * blend;
        } else {
            const float blend = 1.0f - std::pow(0.0001f, delta / kAirDeceleration);
            velocity.x -= velocity.x * blend;
            velocity.z -= velocity.z * blend;
        }

        if (moving) {
            const float targetFacing = input.firstPerson ? input.cameraYaw : std::atan2(worldX, worldZ);
            const float difference = std::remainder(targetFacing - facing, 2.0f * kPi);
            facing += std::clamp(
                difference,
                -kTurnRate * (input.firstPerson ? kFirstPersonTurnMultiplier : 1.0f) * delta,
                kTurnRate * (input.firstPerson ? kFirstPersonTurnMultiplier : 1.0f) * delta);
        } else if (input.firstPerson) {
            const float difference = std::remainder(input.cameraYaw - facing, 2.0f * kPi);
            facing += std::clamp(
                difference,
                -kTurnRate * kFirstPersonTurnMultiplier * delta,
                kTurnRate * kFirstPersonTurnMultiplier * delta);
        }

        if (jumpBuffer_ > 0.0f && (wasGrounded || coyoteTime_ > 0.0f)) {
            velocity.y = kJumpPower;
            inheritedPlatformVelocity = {
                supportDisplacement.x / delta,
                supportDisplacement.y / delta,
                supportDisplacement.z / delta
            };
            grounded = false;
            coyoteTime_ = 0.0f;
            jumpBuffer_ = 0.0f;
        }
        velocity.y = std::max(-kTerminalVelocity, velocity.y - kGravity * delta);
        grounded = false;
        groundColliderId_ = 0;

        const float moveY = velocity.y * delta;
        const Aabb queryBounds{
            { position.x - kHalfWidth - std::abs(velocity.x * delta) - 1.0f,
              position.y - kHalfHeight - std::abs(moveY) - 1.0f,
              position.z - kHalfWidth - std::abs(velocity.z * delta) - 1.0f },
            { position.x + kHalfWidth + std::abs(velocity.x * delta) + 1.0f,
              position.y + kHalfHeight + std::abs(moveY) + 1.0f,
              position.z + kHalfWidth + std::abs(velocity.z * delta) + 1.0f }
        };
        Query(world, queryBounds);
        Depenetrate(world);
        Query(world, {
            { position.x - kHalfWidth - std::abs(velocity.x * delta) - 1.0f,
              position.y - kHalfHeight - std::abs(velocity.y * delta) - 1.0f,
              position.z - kHalfWidth - std::abs(velocity.z * delta) - 1.0f },
            { position.x + kHalfWidth + std::abs(velocity.x * delta) + 1.0f,
              position.y + kHalfHeight + std::abs(velocity.y * delta) + 1.0f,
              position.z + kHalfWidth + std::abs(velocity.z * delta) + 1.0f }
        });

        const float previousBottom = position.y - kHalfHeight;
        MoveAxis(0, velocity.x * delta, world, wasGrounded);
        MoveAxis(2, velocity.z * delta, world, wasGrounded);
        const int steps = std::max(1, static_cast<int>(std::ceil(std::abs(moveY) / kMaxSubstep)));
        const float verticalStep = moveY / static_cast<float>(steps);
        for (int step = 0; step < steps; ++step) {
            MoveAxis(1, verticalStep, world, wasGrounded);
            if (grounded) break;
        }
        ResolveTerrain(world, previousBottom, wasGrounded, previousGroundColliderId);

        if (waterSurface && std::isfinite(*waterSurface)) {
            const float feetY = position.y - kHalfHeight;
            const float immersion = std::clamp(
                (*waterSurface - feetY) / (kHalfHeight * 0.3f), 0.0f, 1.0f);
            if (immersion > 0.0f) {
                velocity.x *= std::exp(-1.6f * delta);
                velocity.z *= std::exp(-1.6f * delta);
                velocity.y += kGravity * immersion * delta;
                velocity.y *= std::exp(-2.2f * delta);
                velocity.y = std::max(velocity.y, -2.5f);
                if (input.jump) velocity.y = std::max(velocity.y, kJumpPower * 0.45f);
            }
        }

        velocity.x += inheritedPlatformVelocity.x;
        velocity.y += inheritedPlatformVelocity.y;
        velocity.z += inheritedPlatformVelocity.z;
        if (grounded) coyoteTime_ = kCoyoteTime;
        else coyoteTime_ = std::max(0.0f, coyoteTime_ - delta);
        jumpBuffer_ = std::max(0.0f, jumpBuffer_ - delta);
        dynamicWorld_ = nullptr;
    }

    static constexpr float HalfWidth() { return kHalfWidth; }
    static constexpr float HalfHeight() { return kHalfHeight; }
    const std::vector<BodyImpulse>& BodyImpulses() const { return bodyImpulses_; }

private:
    void Depenetrate(CollisionWorld& world) {
        constexpr float epsilon = 0.001f;
        constexpr float groundTolerance = 0.35f;
        for (int pass = 0; pass < 4; ++pass) {
            const float minX = position.x - kHalfWidth;
            const float maxX = position.x + kHalfWidth;
            const float minY = position.y - kHalfHeight;
            const float maxY = position.y + kHalfHeight;
            const float minZ = position.z - kHalfWidth;
            const float maxZ = position.z + kHalfWidth;
            Query(world, {
                { minX - 0.01f, minY - 0.01f, minZ - 0.01f },
                { maxX + 0.01f, maxY + 0.01f, maxZ + 0.01f }
            });

            float bestDepth = std::numeric_limits<float>::max();
            int bestAxis = -1;
            Vec3 bestNormal{ 0.0f, 1.0f, 0.0f };
            for (const Aabb* collider : candidates_) {
                if (!collider) continue;
                const Aabb& box = *collider;
                if (box.wedge) {
                    if (maxX <= box.minimum.x || minX >= box.maximum.x ||
                        maxZ <= box.minimum.z || minZ >= box.maximum.z) continue;
                    if (position.y < box.minimum.y) {
                        const float undersidePenetration = maxY - box.minimum.y;
                        if (undersidePenetration > epsilon &&
                            undersidePenetration < bestDepth) {
                            bestDepth = undersidePenetration;
                            bestAxis = 6;
                        }
                        continue;
                    }
                    const float surface = WedgeSurfaceHeight(box, position.x);
                    const float penetration = surface - minY;
                    if (penetration > epsilon && penetration <= kMaxSubstep &&
                        penetration < bestDepth) {
                        bestDepth = penetration;
                        bestAxis = 4;
                    }
                    continue;
                }
                if (box.shape == ColliderShape::OrientedBox) {
                    const auto contact = CapsuleOrientedBoxContact(
                        box, position, kHalfWidth, kHalfHeight);
                    if (contact && contact->penetration < bestDepth) {
                        bestDepth = contact->penetration;
                        bestAxis = 5;
                        bestNormal = contact->normal;
                    }
                    continue;
                }
                if (box.shape != ColliderShape::Box) {
                    if (!Overlaps(box)) continue;
                    const Vec3 playerStart{
                        position.x, position.y - (kHalfHeight - kHalfWidth), position.z
                    };
                    const Vec3 playerEnd{
                        position.x, position.y + (kHalfHeight - kHalfWidth), position.z
                    };
                    Vec3 closestPlayer{};
                    Vec3 closestCollider{};
                    float colliderParameter = 0.0f;
                    const float distanceSquared = SegmentDistanceSquared(
                        playerStart, playerEnd, box.segmentStart, box.segmentEnd,
                        &closestPlayer, &closestCollider, &colliderParameter);
                    const float distance = std::sqrt(distanceSquared);
                    const float colliderRadius = box.radius +
                        (box.endRadius - box.radius) * colliderParameter;
                    const float penetration = kHalfWidth + colliderRadius - distance;
                    if (penetration > epsilon && penetration < bestDepth) {
                        bestDepth = penetration;
                        bestAxis = 5;
                        if (distance > 1e-6f) {
                            bestNormal = {
                                (closestPlayer.x - closestCollider.x) / distance,
                                (closestPlayer.y - closestCollider.y) / distance,
                                (closestPlayer.z - closestCollider.z) / distance
                            };
                        }
                    }
                    continue;
                }
                if (box.maximum.y <= minY + groundTolerance) continue;
                const float overlapX = std::min(maxX, box.maximum.x) - std::max(minX, box.minimum.x);
                const float overlapY = std::min(maxY, box.maximum.y) - std::max(minY, box.minimum.y);
                const float overlapZ = std::min(maxZ, box.maximum.z) - std::max(minZ, box.minimum.z);
                if (overlapX <= epsilon || overlapY <= epsilon || overlapZ <= epsilon) continue;

                const std::array<std::pair<float, int>, 5> separations{ {
                    { box.maximum.x - minX, 0 },
                    { maxX - box.minimum.x, 1 },
                    { box.maximum.z - minZ, 2 },
                    { maxZ - box.minimum.z, 3 },
                    { box.maximum.y - minY, 4 }
                } };
                for (const auto& [depth, axis] : separations) {
                    if (depth < bestDepth) {
                        bestDepth = depth;
                        bestAxis = axis;
                    }
                }
            }

            float terrainSurface = minY;
            const bool hasTerrainSurface =
                world.SampleTerrainHeight(position.x, position.z, terrainSurface);
            const float terrainPenetration = hasTerrainSurface ? terrainSurface - minY : 0.0f;
            if (terrainPenetration > epsilon && terrainPenetration < bestDepth) {
                bestDepth = terrainPenetration;
                bestAxis = 4;
            }

            if (bestAxis < 0 || !std::isfinite(bestDepth)) return;
            const float push = bestDepth + kCollisionSkin;
            if (bestAxis == 0) position.x += push;
            else if (bestAxis == 1) position.x -= push;
            else if (bestAxis == 2) position.z += push;
            else if (bestAxis == 3) position.z -= push;
            else if (bestAxis == 5) {
                position.x += bestNormal.x * push;
                position.y += bestNormal.y * push;
                position.z += bestNormal.z * push;
                if (bestNormal.y > 0.0f) velocity.y = std::max(0.0f, velocity.y);
            } else if (bestAxis == 6) {
                position.y -= push;
                velocity.y = std::min(0.0f, velocity.y);
            } else {
                position.y += push;
                velocity.y = std::max(0.0f, velocity.y);
            }
        }
    }

    void ResolveTerrain(
        const CollisionWorld& world,
        float previousBottom,
        bool wasGrounded,
        uint64_t previousGroundColliderId) {
        if (velocity.y > 0.0f || world.terrain_.empty()) return;
        float surfaceHeight = 0.0f;
        if (!world.SampleTerrainHeight(position.x, position.z, surfaceHeight)) return;

        const float bottom = position.y - kHalfHeight;
        const bool crossedSurface = bottom <= surfaceHeight && previousBottom >= surfaceHeight;
        const bool colliderSupportAboveTerrain =
            grounded && bottom > surfaceHeight + 0.001f;
        const bool previouslySupportedAboveTerrain =
            wasGrounded && previousGroundColliderId != 0 &&
            previousBottom > surfaceHeight + 0.001f;
        const bool followingGround = !colliderSupportAboveTerrain &&
            !previouslySupportedAboveTerrain &&
            wasGrounded && bottom <= surfaceHeight + kMaxSubstep &&
            previousBottom >= surfaceHeight - kMaxSubstep;
        if (crossedSurface || followingGround) {
            position.y = surfaceHeight + kHalfHeight;
            velocity.y = 0.0f;
            grounded = true;
            groundColliderId_ = 0;
        }
    }

    void Query(CollisionWorld& world, const Aabb& bounds) {
        world.QueryColliders(bounds, candidates_);
        candidates_.erase(std::remove_if(
            candidates_.begin(), candidates_.end(),
            [](const Aabb* collider) {
                return collider && collider->dynamicBodiesOnly;
            }), candidates_.end());
        if (dynamicWorld_) {
            dynamicWorld_->QueryColliders(bounds, dynamicCandidates_);
            candidates_.insert(candidates_.end(), dynamicCandidates_.begin(), dynamicCandidates_.end());
        }
    }

    bool CanOccupyAt(
        const CollisionWorld&,
        const Aabb* ignoredCollider,
        float bottomY) const {
        const float minY = bottomY;
        for (const Aabb* collider : candidates_) {
            if (!collider || collider == ignoredCollider) continue;
            const Aabb& box = *collider;
            if (box.maximum.y <= minY + 0.001f) continue;
            if (box.wedge && WedgeSurfaceHeight(box, position.x) <= minY + 0.001f) continue;
            if (OverlapsAt(box, bottomY + kHalfHeight)) return false;
        }
        return true;
    }

    void MoveAxis(
        int axis,
        float distance,
        CollisionWorld& world,
        bool wasGrounded,
        uint64_t ignoredColliderId = 0) {
        if (std::abs(distance) < 1e-7f) return;
        float maxSubstep = kMaxSubstep;
        if (axis != 1) {
            for (const TerrainSurface& terrain : world.terrain_) {
                if (terrain.resolution < 2) continue;
                const float samplesPerAxis = static_cast<float>(terrain.resolution - 1);
                const float cellU = std::hypot(terrain.axisU.x, terrain.axisU.z) / samplesPerAxis;
                const float cellV = std::hypot(terrain.axisV.x, terrain.axisV.z) / samplesPerAxis;
                const float cellSize = std::min(cellU, cellV);
                if (std::isfinite(cellSize) && cellSize > 1e-5f) {
                    maxSubstep = std::min(maxSubstep, std::max(0.005f, cellSize * 0.5f));
                }
            }
        }
        const int steps = std::max(1, static_cast<int>(std::ceil(std::abs(distance) / maxSubstep)));
        const float step = distance / static_cast<float>(steps);
        for (int iteration = 0; iteration < steps; ++iteration) {
            const float previousCoordinate = Coordinate(axis);
            const float previousY = position.y;
            const bool previousGrounded = grounded;
            Coordinate(axis) += step;
            for (const Aabb* collider : candidates_) {
                if (!collider) continue;
                const Aabb& box = *collider;
                if (ignoredColliderId != 0 && box.entityId == ignoredColliderId) continue;
                if (!Overlaps(box)) continue;
                if (box.wedge && axis != 1) {
                    const float surface = WedgeSurfaceHeight(box, position.x);
                    const float feet = position.y - kHalfHeight;
                    if (feet >= surface - 0.001f) continue;
                    const float stepHeight = surface - feet;
                    if (position.y >= box.minimum.y && wasGrounded &&
                        velocity.y <= 0.0f && stepHeight <= kMaxSubstep) {
                        position.y = surface + kHalfHeight;
                        velocity.y = 0.0f;
                        grounded = true;
                        groundColliderId_ = box.entityId;
                        groundedOnIce_ = box.ice;
                        continue;
                    }
                }
                if (box.wedge && axis == 1) {
                    const float surface = WedgeSurfaceHeight(box, position.x);
                    const float bottom = position.y - kHalfHeight;
                    if (step < 0.0f) {
                        const float previousBottom = bottom - step;
                        if (bottom <= surface &&
                            previousBottom >= box.minimum.y - 0.001f) {
                            position.y = surface + kHalfHeight;
                            velocity.y = 0.0f;
                            grounded = true;
                            groundColliderId_ = box.entityId;
                            groundedOnIce_ = box.ice;
                            break;
                        }
                        if (position.y < box.minimum.y || bottom >= surface) continue;
                        position.y = surface + kHalfHeight;
                        velocity.y = 0.0f;
                        grounded = true;
                        groundColliderId_ = box.entityId;
                        groundedOnIce_ = box.ice;
                        break;
                    }
                    if (step > 0.0f) {
                        if (bottom >= surface - 0.001f) continue;
                        position.y = position.y < box.minimum.y
                            ? box.minimum.y - kHalfHeight
                            : surface + kHalfHeight;
                        velocity.y = 0.0f;
                        break;
                    }
                    continue;
                }
                if (box.shape == ColliderShape::OrientedBox) {
                    const auto contact = CapsuleOrientedBoxContact(
                        box, position, kHalfWidth, kHalfHeight);
                    if (!contact) continue;
                    Coordinate(axis) = previousCoordinate;

                    const Vec3 centerOfMass = box.hasCenterOfMass
                        ? box.centerOfMass : box.orientedCenter;
                    const Vec3 arm{
                        contact->point.x - centerOfMass.x,
                        contact->point.y - centerOfMass.y,
                        contact->point.z - centerOfMass.z
                    };
                    const Vec3 angularVelocityAtContact = CrossVector(box.angularVelocity, arm);
                    const Vec3 bodyVelocityAtContact{
                        box.velocity.x + angularVelocityAtContact.x,
                        box.velocity.y + angularVelocityAtContact.y,
                        box.velocity.z + angularVelocityAtContact.z
                    };
                    const Vec3 relativeVelocity{
                        velocity.x - bodyVelocityAtContact.x,
                        velocity.y - bodyVelocityAtContact.y,
                        velocity.z - bodyVelocityAtContact.z
                    };
                    const float normalVelocity = DotVector(relativeVelocity, contact->normal);
                    if (box.dynamicBody && normalVelocity < 0.0f) {
                        AddBodyImpulse(
                            box, contact->normal, -normalVelocity, contact->point);
                    }
                    if (normalVelocity < 0.0f) {
                        velocity.x -= contact->normal.x * normalVelocity;
                        velocity.y -= contact->normal.y * normalVelocity;
                        velocity.z -= contact->normal.z * normalVelocity;
                    }
                    if (axis == 1 && step < 0.0f && contact->normal.y > 0.5f) {
                        grounded = true;
                        groundColliderId_ = box.entityId;
                        groundedOnIce_ = box.ice;
                    }
                    break;
                }
                if (box.dynamicBody && box.shape == ColliderShape::Sphere) {
                    const auto contact = CapsuleSphereContact(
                        box, position, kHalfWidth, kHalfHeight);
                    Coordinate(axis) = previousCoordinate;
                    if (contact) {
                        const Vec3 centerOfMass = box.hasCenterOfMass
                            ? box.centerOfMass
                            : box.segmentStart;
                        const Vec3 arm{
                            contact->point.x - centerOfMass.x,
                            contact->point.y - centerOfMass.y,
                            contact->point.z - centerOfMass.z
                        };
                        const Vec3 angularVelocityAtContact =
                            CrossVector(box.angularVelocity, arm);
                        const Vec3 bodyVelocityAtContact{
                            box.velocity.x + angularVelocityAtContact.x,
                            box.velocity.y + angularVelocityAtContact.y,
                            box.velocity.z + angularVelocityAtContact.z
                        };
                        const Vec3 relativeVelocity{
                            velocity.x - bodyVelocityAtContact.x,
                            velocity.y - bodyVelocityAtContact.y,
                            velocity.z - bodyVelocityAtContact.z
                        };
                        const float normalVelocity =
                            DotVector(relativeVelocity, contact->normal);
                        if (normalVelocity < 0.0f) {
                            AddBodyImpulse(
                                box, contact->normal, -normalVelocity, contact->point);
                            velocity.x -= contact->normal.x * normalVelocity;
                            velocity.y -= contact->normal.y * normalVelocity;
                            velocity.z -= contact->normal.z * normalVelocity;
                        }
                        if (axis == 1 && step < 0.0f &&
                            contact->normal.y > 0.5f) {
                            grounded = true;
                            groundColliderId_ = box.entityId;
                            groundedOnIce_ = box.ice;
                        }
                    } else {
                        Component(velocity, axis) = 0.0f;
                    }
                    break;
                }
                if (box.shape != ColliderShape::Box) {
                    Coordinate(axis) = previousCoordinate;
                    Component(velocity, axis) = 0.0f;
                    if (axis == 1 && step < 0.0f) {
                        grounded = true;
                        groundColliderId_ = box.entityId;
                        groundedOnIce_ = box.ice;
                    }
                    break;
                }
                if (axis != 1 && wasGrounded && velocity.y <= 0.0f &&
                    !box.wedge && !box.dynamicBody) {
                    const float feet = position.y - kHalfHeight;
                    const float stepHeight = box.maximum.y - feet;
                    if (stepHeight > 0.001f && stepHeight <= kStepUpHeight &&
                        CanOccupyAt(world, &box, box.maximum.y)) {
                        position.y = box.maximum.y + kHalfHeight + kCollisionSkin;
                        velocity.y = 0.0f;
                        grounded = true;
                        groundColliderId_ = box.entityId;
                        groundedOnIce_ = box.ice;
                        continue;
                    }
                }
                const float extent = axis == 1 ? kHalfHeight : kHalfWidth;
                const float relativeVelocity = Component(velocity, axis) - Component(box.velocity, axis);
                const float closingSpeed = relativeVelocity * (step > 0.0f ? 1.0f : -1.0f);
                if (axis != 1 && box.dynamicBody && closingSpeed > 0.0f) {
                    Vec3 contactNormal{};
                    Component(contactNormal, axis) = step > 0.0f ? -1.0f : 1.0f;
                    Vec3 contactPoint{
                        std::clamp(position.x, box.minimum.x, box.maximum.x),
                        std::clamp(position.y, box.minimum.y, box.maximum.y),
                        std::clamp(position.z, box.minimum.z, box.maximum.z)
                    };
                    Component(contactPoint, axis) =
                        step > 0.0f ? Minimum(box, axis) : Maximum(box, axis);
                    AddBodyImpulse(box, contactNormal, closingSpeed, contactPoint);
                }
                Coordinate(axis) = step > 0.0f
                    ? Minimum(box, axis) - extent
                    : Maximum(box, axis) + extent +
                        (axis == 1 ? kCollisionSkin : 0.0f);
                Component(velocity, axis) = 0.0f;
                if (axis == 1 && step < 0.0f) {
                    grounded = true;
                    groundColliderId_ = box.entityId;
                    groundedOnIce_ = box.ice;
                }
                break;
            }

            if (axis == 1) continue;
            const float horizontalDistance = std::abs(Coordinate(axis) - previousCoordinate);
            if (horizontalDistance < 1e-7f) continue;

            float terrainHeight = 0.0f;
            if (!world.SampleTerrainHeight(position.x, position.z, terrainHeight) ||
                terrainHeight <= position.y - kHalfHeight + 0.001f) continue;

            float previousTerrainHeight = 0.0f;
            const float referenceHeight = world.SampleTerrainHeight(
                axis == 0 ? previousCoordinate : position.x,
                axis == 2 ? previousCoordinate : position.z,
                previousTerrainHeight)
                ? previousTerrainHeight
                : previousY - kHalfHeight;
            const float grade = std::abs(terrainHeight - referenceHeight) / horizontalDistance;
            if (!wasGrounded || velocity.y > 0.0f || !std::isfinite(grade) ||
                grade > kMaximumTerrainGrade) {
                Coordinate(axis) = previousCoordinate;
                position.y = previousY;
                Component(velocity, axis) = 0.0f;
                grounded = previousGrounded;
                groundColliderId_ = 0;
                groundedOnIce_ = false;
                break;
            }

            position.y = terrainHeight + kHalfHeight;
            velocity.y = 0.0f;
            grounded = true;
            groundColliderId_ = 0;
            groundedOnIce_ = false;
        }
    }

    static float WedgeSurfaceHeight(const Aabb& box, float x) {
        const float width = box.maximum.x - box.minimum.x;
        const float alongSlope = width > 1e-6f
            ? std::clamp((x - box.minimum.x) / width, 0.0f, 1.0f)
            : 0.0f;
        return box.minimum.y + (box.maximum.y - box.minimum.y) * alongSlope;
    }

    float& Coordinate(int axis) {
        return axis == 0 ? position.x : (axis == 1 ? position.y : position.z);
    }

    static float& Component(Vec3& vector, int axis) {
        return axis == 0 ? vector.x : (axis == 1 ? vector.y : vector.z);
    }

    static float Component(const Vec3& vector, int axis) {
        return axis == 0 ? vector.x : (axis == 1 ? vector.y : vector.z);
    }

    static float DotVector(Vec3 left, Vec3 right) {
        return left.x * right.x + left.y * right.y + left.z * right.z;
    }

    static Vec3 CrossVector(Vec3 left, Vec3 right) {
        return {
            left.y * right.z - left.z * right.y,
            left.z * right.x - left.x * right.z,
            left.x * right.y - left.y * right.x
        };
    }

    bool Overlaps(const Aabb& box) const {
        return OverlapsAt(box, position.y);
    }

    bool OverlapsAt(const Aabb& box, float centerY) const {
        if (position.x + kHalfWidth <= box.minimum.x || position.x - kHalfWidth >= box.maximum.x ||
            centerY + kHalfHeight <= box.minimum.y || centerY - kHalfHeight >= box.maximum.y ||
            position.z + kHalfWidth <= box.minimum.z || position.z - kHalfWidth >= box.maximum.z) {
            return false;
        }
        if (box.shape == ColliderShape::OrientedBox) {
            return CapsuleOrientedBoxContact(
                box, { position.x, centerY, position.z }, kHalfWidth, kHalfHeight).has_value();
        }
        if (box.shape == ColliderShape::Box) return true;

        const Vec3 playerStart{
            position.x,
            centerY - (kHalfHeight - kHalfWidth),
            position.z
        };
        const Vec3 playerEnd{
            position.x,
            centerY + (kHalfHeight - kHalfWidth),
            position.z
        };
        float colliderParameter = 0.0f;
        const float distanceSquared = SegmentDistanceSquared(
            playerStart, playerEnd, box.segmentStart, box.segmentEnd,
            nullptr, nullptr, &colliderParameter);
        const float colliderRadius = box.radius +
            (box.endRadius - box.radius) * colliderParameter;
        const float radiusSum = kHalfWidth + colliderRadius;
        return distanceSquared < radiusSum * radiusSum;
    }

    static float SegmentDistanceSquared(
        const Vec3& firstStart,
        const Vec3& firstEnd,
        const Vec3& secondStart,
        const Vec3& secondEnd,
        Vec3* closestFirst = nullptr,
        Vec3* closestSecond = nullptr,
        float* closestSecondParameter = nullptr) {
        const Vec3 firstDirection{
            firstEnd.x - firstStart.x,
            firstEnd.y - firstStart.y,
            firstEnd.z - firstStart.z
        };
        const Vec3 secondDirection{
            secondEnd.x - secondStart.x,
            secondEnd.y - secondStart.y,
            secondEnd.z - secondStart.z
        };
        const Vec3 betweenStarts{
            firstStart.x - secondStart.x,
            firstStart.y - secondStart.y,
            firstStart.z - secondStart.z
        };
        const auto dot = [](const Vec3& left, const Vec3& right) {
            return left.x * right.x + left.y * right.y + left.z * right.z;
        };
        const float firstLength = dot(firstDirection, firstDirection);
        const float secondLength = dot(secondDirection, secondDirection);
        const float crossTerm = dot(firstDirection, secondDirection);
        const float firstStartTerm = dot(firstDirection, betweenStarts);
        const float secondStartTerm = dot(secondDirection, betweenStarts);
        float firstParameter = 0.0f;
        float secondParameter = 0.0f;
        if (firstLength <= 1e-8f && secondLength <= 1e-8f) {
            firstParameter = 0.0f;
            secondParameter = 0.0f;
        } else if (firstLength <= 1e-8f) {
            secondParameter = std::clamp(secondStartTerm / secondLength, 0.0f, 1.0f);
        } else if (secondLength <= 1e-8f) {
            firstParameter = std::clamp(-firstStartTerm / firstLength, 0.0f, 1.0f);
        } else {
            const float denominator = firstLength * secondLength - crossTerm * crossTerm;
            firstParameter = denominator > 1e-8f
                ? std::clamp(
                    (crossTerm * secondStartTerm - firstStartTerm * secondLength) / denominator,
                    0.0f, 1.0f)
                : 0.0f;
            secondParameter = (crossTerm * firstParameter + secondStartTerm) / secondLength;
            if (secondParameter < 0.0f) {
                secondParameter = 0.0f;
                firstParameter = std::clamp(-firstStartTerm / firstLength, 0.0f, 1.0f);
            } else if (secondParameter > 1.0f) {
                secondParameter = 1.0f;
                firstParameter = std::clamp(
                    (crossTerm - firstStartTerm) / firstLength, 0.0f, 1.0f);
            }
        }
        const Vec3 firstPoint{
            firstStart.x + firstDirection.x * firstParameter,
            firstStart.y + firstDirection.y * firstParameter,
            firstStart.z + firstDirection.z * firstParameter
        };
        const Vec3 secondPoint{
            secondStart.x + secondDirection.x * secondParameter,
            secondStart.y + secondDirection.y * secondParameter,
            secondStart.z + secondDirection.z * secondParameter
        };
        if (closestFirst) *closestFirst = firstPoint;
        if (closestSecond) *closestSecond = secondPoint;
        if (closestSecondParameter) *closestSecondParameter = secondParameter;
        const float dx = firstPoint.x - secondPoint.x;
        const float dy = firstPoint.y - secondPoint.y;
        const float dz = firstPoint.z - secondPoint.z;
        return dx * dx + dy * dy + dz * dz;
    }

    float Minimum(const Aabb& box, int axis) const {
        return axis == 0 ? box.minimum.x : (axis == 1 ? box.minimum.y : box.minimum.z);
    }

    float Maximum(const Aabb& box, int axis) const {
        return axis == 0 ? box.maximum.x : (axis == 1 ? box.maximum.y : box.maximum.z);
    }

    void AddBodyImpulse(
        const Aabb& body, Vec3 contactNormal, float closingSpeed, Vec3 contactPoint) {
        if (!body.dynamicBody || body.entityId == 0 ||
            !std::isfinite(closingSpeed) || closingSpeed <= 0.0f ||
            !std::isfinite(body.mass) || body.mass <= 0.0f) return;
        constexpr float playerMass = 5.0f;
        const float impulseMagnitude =
            (1.0f + std::clamp(body.restitution, 0.0f, 1.0f)) *
            closingSpeed / (1.0f / playerMass + 1.0f / body.mass);
        if (!std::isfinite(impulseMagnitude) || impulseMagnitude <= 0.0f) return;
        const Vec3 impulseOnBody{
            -contactNormal.x * impulseMagnitude,
            -contactNormal.y * impulseMagnitude,
            -contactNormal.z * impulseMagnitude
        };
        auto found = std::find_if(
            bodyImpulses_.begin(), bodyImpulses_.end(),
            [&](const BodyImpulse& impulse) { return impulse.bodyEntityId == body.entityId; });
        if (found == bodyImpulses_.end()) {
            bodyImpulses_.push_back({ body.entityId, {}, {}, {}, {} });
            found = bodyImpulses_.end() - 1;
        }
        found->impulse.x += impulseOnBody.x;
        found->impulse.y += impulseOnBody.y;
        found->impulse.z += impulseOnBody.z;
        found->contactPoint = contactPoint;
        found->contactNormal = contactNormal;
        const Vec3 centerOfMass = body.hasCenterOfMass
            ? body.centerOfMass
            : (body.shape == ColliderShape::OrientedBox
                ? body.orientedCenter
                : Vec3{
                    (body.minimum.x + body.maximum.x) * 0.5f,
                    (body.minimum.y + body.maximum.y) * 0.5f,
                    (body.minimum.z + body.maximum.z) * 0.5f
                });
        const Vec3 arm{
            contactPoint.x - centerOfMass.x,
            contactPoint.y - centerOfMass.y,
            contactPoint.z - centerOfMass.z
        };
        const Vec3 angularImpulse = CrossVector(arm, impulseOnBody);
        found->angularImpulse.x += angularImpulse.x;
        found->angularImpulse.y += angularImpulse.y;
        found->angularImpulse.z += angularImpulse.z;
    }

    std::vector<const Aabb*> candidates_;
    std::vector<const Aabb*> dynamicCandidates_;
    std::vector<BodyImpulse> bodyImpulses_;
    const CollisionWorld* dynamicWorld_ = nullptr;
    uint64_t groundColliderId_ = 0;
    bool groundedOnIce_ = false;
    float coyoteTime_ = 0.0f;
    float jumpBuffer_ = 0.0f;
    static constexpr float kPi = 3.14159265358979323846f;
    static constexpr float kHalfWidth = 0.45f;
    static constexpr float kHalfHeight = 1.2f;
    static constexpr float kWalkSpeed = 7.5f;
    static constexpr float kJumpPower = 21.0f;
    static constexpr float kGravity = 76.0f;
    static constexpr float kTerminalVelocity = 150.0f;
    static constexpr float kSprintMultiplier = 1.45f;
    static constexpr float kGroundStopping = 0.06f;
    static constexpr float kIceAcceleration = 0.5f;
    static constexpr float kIceFriction = 0.8f;
    static constexpr float kAirResponse = 0.07f;
    static constexpr float kAirDeceleration = 0.28f;
    static constexpr float kTurnRate = 9.5f;
    static constexpr float kFirstPersonTurnMultiplier = 12.0f / kTurnRate;
    static constexpr float kCoyoteTime = 0.12f;
    static constexpr float kJumpBuffer = 0.12f;
    static constexpr float kStepUpHeight = 1.0f;
    static constexpr float kCollisionSkin = 0.002f;
    static constexpr float kMaxSubstep = 0.35f;
    static constexpr float kMaxSupportDisplacement = 4.0f;
    static constexpr float kMaximumTerrainGrade = 3.5f;
};

} // namespace gbphysics
