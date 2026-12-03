#pragma once

#include "avatar_definition.h"

#include <DirectXMath.h>

#include <array>
#include <cstddef>

namespace gbavatar {

struct RenderInstance {
    DirectX::XMFLOAT4X4 world{};
    DirectX::XMFLOAT4X4 normal{};
    DirectX::XMFLOAT4 tint{};
    DirectX::XMFLOAT4 surface{ 0.55f, 0.0f, 0.0f, 0.0f };
};

using RenderInstances = std::array<RenderInstance, kAvatarPartCount>;
using AppearanceColors = std::array<DirectX::XMFLOAT4, kAvatarColorSlotCount>;

inline size_t LimbRotationIndex(MotionChannel channel) {
    switch (channel) {
    case MotionChannel::LeftLeg: return 0;
    case MotionChannel::RightLeg: return 1;
    case MotionChannel::LeftArm: return 2;
    case MotionChannel::RightArm: return 3;
    case MotionChannel::None: return 0;
    }
    return 0;
}

inline DirectX::XMMATRIX BuildAttachmentTransform(
    const AvatarDefinition& definition,
    PartId partId,
    const DirectX::XMFLOAT3& position,
    float facing,
    const std::array<float, 4>& limbRotations) {
    using namespace DirectX;
    const PartDefinition& part = definition.parts[PartIndex(partId)];
    const XMMATRIX root =
        XMMatrixRotationY(facing) *
        XMMatrixTranslation(position.x, position.y - 0.15f, position.z);
    if (part.motion == MotionChannel::None) {
        return XMMatrixTranslation(part.position.x, part.position.y, part.position.z) * root;
    }
    const float pitch = limbRotations[LimbRotationIndex(part.motion)];
    return XMMatrixRotationX(pitch) *
        XMMatrixTranslation(part.pivot.x, part.pivot.y, part.pivot.z) * root;
}

inline RenderInstances BuildRenderInstances(
    const AvatarDefinition& definition,
    const DirectX::XMFLOAT3& position,
    float facing,
    const std::array<float, 4>& limbRotations,
    const AppearanceColors& appearance) {
    using namespace DirectX;
    RenderInstances instances{};
    const XMMATRIX rootRotation = XMMatrixRotationY(facing);
    const XMMATRIX rootTranslation = XMMatrixTranslation(
        position.x, position.y - 0.15f, position.z);
    for (size_t index = 0; index < definition.parts.size(); ++index) {
        const PartDefinition& part = definition.parts[index];
        const float pitch = part.motion == MotionChannel::None
            ? 0.0f
            : limbRotations[LimbRotationIndex(part.motion)];
        Vec3 center = part.position;
        if (part.motion != MotionChannel::None) {
            const XMVECTOR transformed = XMVector3TransformCoord(
                XMVectorSet(0.0f, -part.halfSize.y, 0.0f, 1.0f),
                XMMatrixRotationX(pitch) *
                    XMMatrixTranslation(part.pivot.x, part.pivot.y, part.pivot.z));
            XMFLOAT3 localCenter{};
            XMStoreFloat3(&localCenter, transformed);
            center = { localCenter.x, localCenter.y, localCenter.z };
        }
        const XMMATRIX world =
            XMMatrixScaling(part.halfSize.x, part.halfSize.y, part.halfSize.z) *
            XMMatrixRotationX(pitch) *
            XMMatrixTranslation(center.x, center.y, center.z) *
            rootRotation * rootTranslation;
        XMVECTOR determinant{};
        const XMMATRIX normal = XMMatrixTranspose(XMMatrixInverse(&determinant, world));
        RenderInstance& instance = instances[index];
        XMStoreFloat4x4(&instance.world, world);
        XMStoreFloat4x4(&instance.normal, normal);
        instance.tint = appearance[ColorIndex(part.colorSlot)];
    }
    return instances;
}

} // namespace gbavatar
