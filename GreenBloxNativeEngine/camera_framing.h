#pragma once

#include "game_physics.h"

#include <algorithm>
#include <cmath>
#include <optional>

namespace gbcamera {

inline std::optional<float> FitDistanceToBounds(
    const gbphysics::Aabb& bounds,
    float aspectRatio,
    float verticalFieldOfView,
    float pitch,
    float margin = 1.08f) {
    if (!std::isfinite(aspectRatio) || aspectRatio <= 0.0f ||
        !std::isfinite(verticalFieldOfView) || verticalFieldOfView <= 0.0f ||
        verticalFieldOfView >= 3.14159265f || !std::isfinite(pitch) ||
        !std::isfinite(margin) || margin < 1.0f ||
        !std::isfinite(bounds.minimum.x) || !std::isfinite(bounds.minimum.y) ||
        !std::isfinite(bounds.minimum.z) || !std::isfinite(bounds.maximum.x) ||
        !std::isfinite(bounds.maximum.y) || !std::isfinite(bounds.maximum.z) ||
        bounds.minimum.x > bounds.maximum.x || bounds.minimum.y > bounds.maximum.y ||
        bounds.minimum.z > bounds.maximum.z) return std::nullopt;

    const float tangentVertical = std::tan(verticalFieldOfView * 0.5f);
    const float tangentHorizontal = tangentVertical * aspectRatio;
    if (!std::isfinite(tangentHorizontal) || tangentHorizontal <= 0.0f) return std::nullopt;

    const float centerX = (bounds.minimum.x + bounds.maximum.x) * 0.5f;
    const float centerY = (bounds.minimum.y + bounds.maximum.y) * 0.5f;
    const float centerZ = (bounds.minimum.z + bounds.maximum.z) * 0.5f;
    const float forwardY = std::sin(pitch);
    const float forwardZ = std::cos(pitch);
    const float upY = std::cos(pitch);
    const float upZ = -std::sin(pitch);
    float distance = 0.0f;
    for (float x : { bounds.minimum.x, bounds.maximum.x }) {
        for (float y : { bounds.minimum.y, bounds.maximum.y }) {
            for (float z : { bounds.minimum.z, bounds.maximum.z }) {
                const float relativeX = x - centerX;
                const float relativeY = y - centerY;
                const float relativeZ = z - centerZ;
                const float depth = relativeY * forwardY + relativeZ * forwardZ;
                const float horizontal = std::abs(relativeX);
                const float vertical = std::abs(relativeY * upY + relativeZ * upZ);
                distance = std::max(distance, horizontal / tangentHorizontal - depth);
                distance = std::max(distance, vertical / tangentVertical - depth);
            }
        }
    }
    return std::max(0.1f, distance * margin);
}

}
