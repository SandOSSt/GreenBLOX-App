#include "../frustum_culling.h"

#include <array>
#include <cmath>
#include <iostream>
#include <limits>
#include <stdexcept>

namespace {

void Require(bool condition, const char* message) {
    if (!condition) throw std::runtime_error(message);
}

void TestOrthographicFrustum() {
    const DirectX::XMMATRIX projection = DirectX::XMMatrixOrthographicOffCenterLH(
        -1.0f, 1.0f, -1.0f, 1.0f, 1.0f, 10.0f);
    const gbrender::Frustum frustum = gbrender::ExtractFrustum(projection);
    Require(frustum.valid, "Orthographic view-projection did not produce a valid frustum.");
    Require(gbrender::Intersects(frustum, { { 0.0f, 0.0f, 5.0f }, 0.0f }),
        "An in-frustum point was culled.");
    Require(!gbrender::Intersects(frustum, { { 2.0f, 0.0f, 5.0f }, 0.0f }),
        "A point outside the right plane was retained.");
    Require(!gbrender::Intersects(frustum, { { 0.0f, 0.0f, 0.5f }, 0.0f }),
        "A point behind the near plane was retained.");
    Require(!gbrender::Intersects(frustum, { { 0.0f, 0.0f, 10.5f }, 0.0f }),
        "A point beyond the far plane was retained.");
    Require(gbrender::Intersects(frustum, { { 1.25f, 0.0f, 5.0f }, 0.5f }),
        "A sphere intersecting a frustum plane was incorrectly culled.");
}

void TestTransformedBoundsContainCorners() {
    const DirectX::XMMATRIX world =
        DirectX::XMMatrixScaling(2.0f, 1.0f, 0.5f) *
        DirectX::XMMatrixRotationRollPitchYaw(0.35f, 0.7f, -0.2f) *
        DirectX::XMMatrixTranslation(4.0f, -2.0f, 8.0f);
    DirectX::XMFLOAT4X4 worldData{};
    DirectX::XMStoreFloat4x4(&worldData, world);
    const gbrender::Sphere bounds = gbrender::TransformUnitBox(worldData);
    Require(std::abs(bounds.center.x - 4.0f) < 1e-5f &&
        std::abs(bounds.center.y + 2.0f) < 1e-5f &&
        std::abs(bounds.center.z - 8.0f) < 1e-5f,
        "Transformed bounds used the wrong instance center.");

    for (float x : { -1.0f, 1.0f }) {
        for (float y : { -1.0f, 1.0f }) {
            for (float z : { -1.0f, 1.0f }) {
                DirectX::XMFLOAT3 corner{};
                DirectX::XMStoreFloat3(&corner, DirectX::XMVector3TransformCoord(
                    DirectX::XMVectorSet(x, y, z, 1.0f), world));
                const float dx = corner.x - bounds.center.x;
                const float dy = corner.y - bounds.center.y;
                const float dz = corner.z - bounds.center.z;
                Require(std::sqrt(dx * dx + dy * dy + dz * dz) <= bounds.radius + 1e-4f,
                    "Transformed instance bound excluded one of its box corners.");
            }
        }
    }
}

void TestGeometryBoundsFrustumCulling() {
    const DirectX::XMMATRIX projection =
        DirectX::XMMatrixOrthographicOffCenterLH(
            -1.0f, 1.0f, -1.0f, 1.0f, 1.0f, 10.0f);
    const gbrender::Frustum frustum = gbrender::ExtractFrustum(projection);
    const gbrender::Sphere visible = gbrender::FromBounds(
        { 0.8f, -0.2f, 4.8f }, { 1.2f, 0.2f, 5.2f });
    const gbrender::Sphere outside = gbrender::FromBounds(
        { 2.0f, -0.2f, 4.8f }, { 2.4f, 0.2f, 5.2f });
    Require(gbrender::Intersects(frustum, visible),
        "A custom geometry bound intersecting the frustum was culled.");
    Require(!gbrender::Intersects(frustum, outside),
        "A custom geometry bound outside the frustum was retained.");
}

void TestInvalidBoundsFailOpen() {
    const DirectX::XMMATRIX invalidMatrix = DirectX::XMMatrixSet(
        0.0f, 0.0f, 0.0f, 0.0f,
        0.0f, 0.0f, 0.0f, 0.0f,
        0.0f, 0.0f, 0.0f, 0.0f,
        0.0f, 0.0f, 0.0f, 0.0f);
    const gbrender::Frustum invalidFrustum =
        gbrender::ExtractFrustum(invalidMatrix);
    Require(!invalidFrustum.valid, "A zero matrix produced a valid frustum.");
    Require(gbrender::Intersects(
            invalidFrustum, { { 100.0f, 100.0f, 100.0f }, 0.0f }),
        "An invalid frustum culled an instance.");

    const DirectX::XMMATRIX validMatrix =
        DirectX::XMMatrixOrthographicOffCenterLH(
            -1.0f, 1.0f, -1.0f, 1.0f, 1.0f, 10.0f);
    const gbrender::Frustum validFrustum =
        gbrender::ExtractFrustum(validMatrix);
    Require(gbrender::Intersects(
            validFrustum, {
                { std::numeric_limits<float>::quiet_NaN(), 0.0f, 5.0f }, 0.0f }),
        "An invalid instance bound was culled.");
}

} // namespace

int main() {
    try {
        TestOrthographicFrustum();
        TestTransformedBoundsContainCorners();
        TestGeometryBoundsFrustumCulling();
        TestInvalidBoundsFailOpen();
        std::cout << "Render frustum-culling tests passed.\n";
        return 0;
    } catch (const std::exception& error) {
        std::cerr << "Render frustum-culling test failed: " << error.what() << '\n';
        return 1;
    }
}
