#pragma once

#include "game_physics.h"

#include <algorithm>
#include <cmath>
#include <optional>

namespace gbphysics {

inline constexpr float kFirstPersonCameraDistance = 0.35f;
inline constexpr float kMinimumThirdPersonCameraDistance = 2.5f;
inline constexpr float kCameraObstructionClearance = 0.12f;

inline std::optional<float> CameraObstructionDistance(
    Vec3 origin,
    Vec3 direction,
    const Aabb& bounds,
    float maxDistance,
    float radius) {
    if (!std::isfinite(origin.x) || !std::isfinite(origin.y) || !std::isfinite(origin.z) ||
        !std::isfinite(direction.x) || !std::isfinite(direction.y) ||
        !std::isfinite(direction.z) || !std::isfinite(maxDistance) ||
        !std::isfinite(radius) || maxDistance <= 0.0f || radius < 0.0f ||
        bounds.minimum.x > bounds.maximum.x || bounds.minimum.y > bounds.maximum.y ||
        bounds.minimum.z > bounds.maximum.z) return std::nullopt;

    const float directionLength = std::sqrt(
        direction.x * direction.x + direction.y * direction.y + direction.z * direction.z);
    if (!std::isfinite(directionLength) || directionLength < 1e-6f) return std::nullopt;
    direction.x /= directionLength;
    direction.y /= directionLength;
    direction.z /= directionLength;

    const float origins[] = { origin.x, origin.y, origin.z };
    const float directions[] = { direction.x, direction.y, direction.z };
    const float minimums[] = {
        bounds.minimum.x - radius, bounds.minimum.y - radius, bounds.minimum.z - radius
    };
    const float maximums[] = {
        bounds.maximum.x + radius, bounds.maximum.y + radius, bounds.maximum.z + radius
    };
    float nearDistance = 0.0f;
    float farDistance = maxDistance;
    for (size_t axis = 0; axis < 3; ++axis) {
        if (std::abs(directions[axis]) < 1e-6f) {
            if (origins[axis] < minimums[axis] || origins[axis] > maximums[axis]) {
                return std::nullopt;
            }
            continue;
        }

        float first = (minimums[axis] - origins[axis]) / directions[axis];
        float second = (maximums[axis] - origins[axis]) / directions[axis];
        if (first > second) std::swap(first, second);
        nearDistance = std::max(nearDistance, first);
        farDistance = std::min(farDistance, second);
        if (nearDistance > farDistance) return std::nullopt;
    }

    if (farDistance < 0.0f || nearDistance > maxDistance) return std::nullopt;
    return std::max(0.0f, nearDistance);
}

inline bool IsFirstPersonCameraRequested(float targetDistance) {
    return std::isfinite(targetDistance) &&
        targetDistance <= kFirstPersonCameraDistance;
}

inline bool CameraObstructionAllowed(const Aabb& bounds) {
    return !bounds.cameraIgnore && !bounds.dynamicBody &&
        !bounds.dynamicBodiesOnly && !bounds.playerOnly;
}

inline bool LineOfSightBlocked(
    const CollisionWorld& world,
    const CollisionWorld* dynamicWorld,
    Vec3 origin,
    Vec3 target,
    float endpointClearance = 0.12f) {
    const Vec3 delta{
        target.x - origin.x,
        target.y - origin.y,
        target.z - origin.z
    };
    const float distance = std::sqrt(
        delta.x * delta.x + delta.y * delta.y + delta.z * delta.z);
    if (!std::isfinite(distance) || !std::isfinite(endpointClearance) ||
        distance <= endpointClearance || endpointClearance < 0.0f) {
        return false;
    }

    const Vec3 direction{
        delta.x / distance,
        delta.y / distance,
        delta.z / distance
    };
    const float maxDistance = distance - endpointClearance;
    const auto worldBlocksLineOfSight = [&](const CollisionWorld& collisionWorld) {
        std::vector<const Aabb*> candidates;
        constexpr float queryStep = 4.0f;
        for (float segmentStart = 0.0f; segmentStart < maxDistance;
             segmentStart += queryStep) {
            const float segmentEnd = std::min(maxDistance, segmentStart + queryStep);
            const Vec3 first{
                origin.x + direction.x * segmentStart,
                origin.y + direction.y * segmentStart,
                origin.z + direction.z * segmentStart
            };
            const Vec3 second{
                origin.x + direction.x * segmentEnd,
                origin.y + direction.y * segmentEnd,
                origin.z + direction.z * segmentEnd
            };
            const Aabb segmentBounds{
                {
                    std::min(first.x, second.x),
                    std::min(first.y, second.y),
                    std::min(first.z, second.z)
                },
                {
                    std::max(first.x, second.x),
                    std::max(first.y, second.y),
                    std::max(first.z, second.z)
                }
            };
            collisionWorld.QueryColliders(segmentBounds, candidates);
            for (const Aabb* collider : candidates) {
                if (!collider || collider->playerOnly || collider->dynamicBodiesOnly) continue;

                Aabb bounds = *collider;
                Vec3 rayOrigin = origin;
                Vec3 rayDirection = direction;
                if (collider->shape == ColliderShape::OrientedBox) {
                    const Vec3 offset{
                        origin.x - collider->orientedCenter.x,
                        origin.y - collider->orientedCenter.y,
                        origin.z - collider->orientedCenter.z
                    };
                    const auto toLocal = [&](Vec3 value) {
                        return Vec3{
                            value.x * collider->orientedAxes[0].x +
                                value.y * collider->orientedAxes[0].y +
                                value.z * collider->orientedAxes[0].z,
                            value.x * collider->orientedAxes[1].x +
                                value.y * collider->orientedAxes[1].y +
                                value.z * collider->orientedAxes[1].z,
                            value.x * collider->orientedAxes[2].x +
                                value.y * collider->orientedAxes[2].y +
                                value.z * collider->orientedAxes[2].z
                        };
                    };
                    rayOrigin = toLocal(offset);
                    rayDirection = toLocal(direction);
                    bounds.minimum = {
                        -collider->orientedHalfExtents.x,
                        -collider->orientedHalfExtents.y,
                        -collider->orientedHalfExtents.z
                    };
                    bounds.maximum = collider->orientedHalfExtents;
                }
                if (CameraObstructionDistance(
                        rayOrigin, rayDirection, bounds, maxDistance, 0.0f)) {
                    return true;
                }
            }
        }
        return false;
    };

    return worldBlocksLineOfSight(world) ||
        (dynamicWorld && worldBlocksLineOfSight(*dynamicWorld));
}

inline float CameraDistanceAfterObstruction(
    float requestedDistance, float obstructionDistance) {
    if (!std::isfinite(requestedDistance) ||
        !std::isfinite(obstructionDistance) ||
        requestedDistance <= kFirstPersonCameraDistance ||
        obstructionDistance >= requestedDistance) {
        return requestedDistance;
    }
    const float minimumDistance =
        std::min(requestedDistance, kMinimumThirdPersonCameraDistance);
    return std::min(requestedDistance, std::max(
        minimumDistance, obstructionDistance - kCameraObstructionClearance));
}

}
