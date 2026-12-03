#pragma once

#include <array>
#include <cstddef>
#include <string_view>

namespace gbavatar {

enum class PartId : size_t {
    Torso,
    Shirt,
    Head,
    LeftArm,
    RightArm,
    LeftLeg,
    RightLeg,
    LeftEye,
    RightEye,
    Mouth,
};

inline constexpr size_t kAvatarPartCount = 10;

enum class ColorSlot : size_t {
    Head,
    Torso,
    LeftArm,
    RightArm,
    LeftLeg,
    RightLeg,
    Shirt,
    Face,
};

inline constexpr size_t kAvatarColorSlotCount = 8;

enum class MotionChannel {
    None,
    LeftArm,
    RightArm,
    LeftLeg,
    RightLeg,
};

struct Vec3 {
    float x;
    float y;
    float z;
};

struct PartDefinition {
    Vec3 halfSize;
    Vec3 position;
    Vec3 pivot;
    ColorSlot colorSlot;
    MotionChannel motion;
};

struct AttachmentPoint {
    std::string_view name;
    PartId parent;
    Vec3 position;
};

struct AvatarDefinition {
    std::array<PartDefinition, kAvatarPartCount> parts;
    std::array<AttachmentPoint, 8> attachments;
    float collisionRadius;
    float collisionHalfHeight;
};

inline constexpr AvatarDefinition kR6Definition{
    {{
        { { 0.34f, 0.34f, 0.17f }, { 0.0f, 0.0f, 0.0f }, { 0.0f, 0.0f, 0.0f }, ColorSlot::Torso, MotionChannel::None },
        { { 0.3298f, 0.3264f, 0.1632f }, { 0.0f, 0.0f, 0.0f }, { 0.0f, 0.0f, 0.0f }, ColorSlot::Shirt, MotionChannel::None },
        { { 0.2125f, 0.2125f, 0.2125f }, { 0.0f, 0.551f, 0.0f }, { 0.0f, 0.0f, 0.0f }, ColorSlot::Head, MotionChannel::None },
        { { 0.17f, 0.34f, 0.17f }, { 0.0f, 0.0f, 0.0f }, { -0.51f, 0.34f, 0.0f }, ColorSlot::LeftArm, MotionChannel::LeftArm },
        { { 0.17f, 0.34f, 0.17f }, { 0.0f, 0.0f, 0.0f }, { 0.51f, 0.34f, 0.0f }, ColorSlot::RightArm, MotionChannel::RightArm },
        { { 0.17f, 0.34f, 0.17f }, { 0.0f, 0.0f, 0.0f }, { -0.17f, -0.34f, 0.0f }, ColorSlot::LeftLeg, MotionChannel::LeftLeg },
        { { 0.17f, 0.34f, 0.17f }, { 0.0f, 0.0f, 0.0f }, { 0.17f, -0.34f, 0.0f }, ColorSlot::RightLeg, MotionChannel::RightLeg },
        { { 0.025f, 0.045f, 0.012f }, { -0.07f, 0.59f, 0.22f }, { 0.0f, 0.0f, 0.0f }, ColorSlot::Face, MotionChannel::None },
        { { 0.025f, 0.045f, 0.012f }, { 0.07f, 0.59f, 0.22f }, { 0.0f, 0.0f, 0.0f }, ColorSlot::Face, MotionChannel::None },
        { { 0.06f, 0.012f, 0.012f }, { 0.0f, 0.49f, 0.22f }, { 0.0f, 0.0f, 0.0f }, ColorSlot::Face, MotionChannel::None },
    }},
    {{
        { "HeadTop", PartId::Head, { 0.0f, 0.7635f, 0.0f } },
        { "HeadFront", PartId::Head, { 0.0f, 0.551f, 0.2125f } },
        { "LeftShoulder", PartId::Torso, { -0.51f, 0.34f, 0.0f } },
        { "RightShoulder", PartId::Torso, { 0.51f, 0.34f, 0.0f } },
        { "LeftHip", PartId::Torso, { -0.17f, -0.34f, 0.0f } },
        { "RightHip", PartId::Torso, { 0.17f, -0.34f, 0.0f } },
        { "TorsoFront", PartId::Torso, { 0.0f, 0.0f, 0.17f } },
        { "TorsoBack", PartId::Torso, { 0.0f, 0.0f, -0.17f } },
    }},
    0.45f,
    1.2f,
};

constexpr size_t PartIndex(PartId part) {
    return static_cast<size_t>(part);
}

constexpr size_t ColorIndex(ColorSlot slot) {
    return static_cast<size_t>(slot);
}

} // namespace gbavatar
