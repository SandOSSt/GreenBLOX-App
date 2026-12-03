#pragma once

#include <DirectXMath.h>

#include <array>
#include <cmath>

namespace gbrender {

struct Plane {
    DirectX::XMFLOAT3 normal{};
    float offset = 0.0f;
};

struct Frustum {
    std::array<Plane, 6> planes{};
    bool valid = false;
};

struct Sphere {
    DirectX::XMFLOAT3 center{};
    float radius = 0.0f;
};

inline Sphere FromBounds(
    DirectX::XMFLOAT3 minimum, DirectX::XMFLOAT3 maximum) {
    const DirectX::XMFLOAT3 center{
        (minimum.x + maximum.x) * 0.5f,
        (minimum.y + maximum.y) * 0.5f,
        (minimum.z + maximum.z) * 0.5f
    };
    const float x = maximum.x - center.x;
    const float y = maximum.y - center.y;
    const float z = maximum.z - center.z;
    return { center, std::sqrt(x * x + y * y + z * z) };
}

inline Frustum ExtractFrustum(DirectX::FXMMATRIX viewProjection) {
    DirectX::XMFLOAT4X4 matrix{};
    DirectX::XMStoreFloat4x4(&matrix, viewProjection);
    const auto column = [&matrix](int index) {
        return DirectX::XMFLOAT4{
            matrix.m[0][index], matrix.m[1][index],
            matrix.m[2][index], matrix.m[3][index]
        };
    };
    const DirectX::XMFLOAT4 x = column(0);
    const DirectX::XMFLOAT4 y = column(1);
    const DirectX::XMFLOAT4 z = column(2);
    const DirectX::XMFLOAT4 w = column(3);
    const std::array<DirectX::XMFLOAT4, 6> coefficients{{
        { w.x + x.x, w.y + x.y, w.z + x.z, w.w + x.w },
        { w.x - x.x, w.y - x.y, w.z - x.z, w.w - x.w },
        { w.x + y.x, w.y + y.y, w.z + y.z, w.w + y.w },
        { w.x - y.x, w.y - y.y, w.z - y.z, w.w - y.w },
        z,
        { w.x - z.x, w.y - z.y, w.z - z.z, w.w - z.w }
    }};

    Frustum result;
    for (size_t index = 0; index < coefficients.size(); ++index) {
        const DirectX::XMFLOAT4& coefficient = coefficients[index];
        const float length = std::sqrt(
            coefficient.x * coefficient.x +
            coefficient.y * coefficient.y +
            coefficient.z * coefficient.z);
        if (!std::isfinite(length) || length <= 1e-8f ||
            !std::isfinite(coefficient.w)) return {};
        result.planes[index] = {
            { coefficient.x / length, coefficient.y / length,
                coefficient.z / length },
            coefficient.w / length
        };
    }
    result.valid = true;
    return result;
}

inline Sphere TransformUnitBox(const DirectX::XMFLOAT4X4& world) {
    const float extentX =
        std::abs(world.m[0][0]) + std::abs(world.m[1][0]) + std::abs(world.m[2][0]);
    const float extentY =
        std::abs(world.m[0][1]) + std::abs(world.m[1][1]) + std::abs(world.m[2][1]);
    const float extentZ =
        std::abs(world.m[0][2]) + std::abs(world.m[1][2]) + std::abs(world.m[2][2]);
    return {
        { world.m[3][0], world.m[3][1], world.m[3][2] },
        std::sqrt(extentX * extentX + extentY * extentY + extentZ * extentZ)
    };
}

inline bool Intersects(const Frustum& frustum, const Sphere& sphere) {
    if (!frustum.valid || !std::isfinite(sphere.center.x) ||
        !std::isfinite(sphere.center.y) || !std::isfinite(sphere.center.z) ||
        !std::isfinite(sphere.radius) || sphere.radius < 0.0f) return true;
    for (const Plane& plane : frustum.planes) {
        const float distance =
            plane.normal.x * sphere.center.x +
            plane.normal.y * sphere.center.y +
            plane.normal.z * sphere.center.z + plane.offset;
        if (distance < -sphere.radius) return false;
    }
    return true;
}

} // namespace gbrender
