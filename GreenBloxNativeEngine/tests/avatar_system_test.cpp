#include "../avatar_controller.h"
#include "../avatar_equipment.h"
#include "../avatar_rendering.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <iostream>
#include <stdexcept>

namespace {

void Require(bool condition, const char* message) {
    if (!condition) throw std::runtime_error(message);
}

float MinimumWorldY(const DirectX::XMFLOAT4X4& world) {
    using namespace DirectX;
    const XMMATRIX transform = XMLoadFloat4x4(&world);
    float minimumY = 1e30f;
    for (int x = -1; x <= 1; x += 2) {
        for (int y = -1; y <= 1; y += 2) {
            for (int z = -1; z <= 1; z += 2) {
                const XMVECTOR corner = XMVector3TransformCoord(
                    XMVectorSet(
                        static_cast<float>(x),
                        static_cast<float>(y),
                        static_cast<float>(z),
                        1.0f),
                    transform);
                XMFLOAT3 position{};
                XMStoreFloat3(&position, corner);
                minimumY = std::min(minimumY, position.y);
            }
        }
    }
    return minimumY;
}

void TestDefinitionAndAttachments() {
    static_assert(gbavatar::kR6Definition.parts.size() == 10);
    static_assert(gbavatar::kR6Definition.collisionRadius ==
        gbphysics::PlayerController::HalfWidth());
    static_assert(gbavatar::kR6Definition.collisionHalfHeight ==
        gbphysics::PlayerController::HalfHeight());
    Require(gbavatar::kR6Definition.parts[gbavatar::PartIndex(
        gbavatar::PartId::Head)].halfSize.y == 0.2125f,
        "The R6 head dimensions changed unexpectedly.");
    Require(gbavatar::kR6Definition.parts[gbavatar::PartIndex(
        gbavatar::PartId::LeftArm)].pivot.x == -0.51f,
        "The R6 left-arm pivot changed unexpectedly.");
    Require(gbavatar::kR6Definition.attachments[0].name == "HeadTop" &&
        gbavatar::kR6Definition.attachments[0].parent == gbavatar::PartId::Head,
        "The head-top attachment was not defined on the head.");
    Require(gbavatar::kR6Definition.attachments[2].name == "LeftShoulder" &&
        gbavatar::kR6Definition.attachments[2].parent == gbavatar::PartId::Torso,
        "The left-shoulder attachment was not defined on the torso.");
}

void TestControllerKeepsPhysicsAndOwnsPose() {
    gbavatar::AvatarController controller;
    controller.grounded = true;
    controller.velocity = { 16.0f, 0.0f, 0.0f };
    controller.UpdateAvatarAnimation(0.1f);
    const float swing = std::sin(0.9f) * 0.6f;
    const auto& walkingPose = controller.LimbRotations();
    Require(std::abs(walkingPose[0] - swing) < 1e-5f &&
        std::abs(walkingPose[1] + swing) < 1e-5f &&
        std::abs(walkingPose[2] + swing) < 1e-5f &&
        std::abs(walkingPose[3] - swing) < 1e-5f,
        "The extracted controller changed the existing R6 walk pose.");

    controller.velocity = {};
    controller.grounded = false;
    controller.UpdateAvatarAnimation(0.1f);
    Require(controller.LimbRotations()[2] < -swing &&
        controller.LimbRotations()[3] < swing,
        "The avatar controller did not blend into the existing jump pose.");
    const auto jumpingPose = controller.LimbRotations();
    controller.UpdateAvatarAnimation(0.0f);
    Require(controller.LimbRotations() == jumpingPose,
        "A non-positive animation delta changed the avatar pose.");
}

void TestSeatContactAndLocalAndRemoteSittingPoses() {
    constexpr float halfPi = 1.57079632679f;
    const gbavatar::SeatSurface seat{
        { 3.0f, 2.0f, 4.0f }, 0.8f, 0.8f, halfPi
    };
    const gbphysics::Vec3 seatedPosition = gbavatar::SeatRootPosition(seat);
    Require(std::abs(seatedPosition.y -
        (seat.topCenter.y + gbphysics::PlayerController::HalfHeight())) < 1e-5f,
        "A seated player was not aligned with the seat top.");
    Require(gbavatar::IsSeatContact(seatedPosition, true, seat),
        "A grounded player on a rotated seat was not detected.");
    Require(!gbavatar::IsSeatContact(seatedPosition, false, seat),
        "An airborne player was detected as sitting on a seat.");
    const gbavatar::SeatSurface narrowSeat{
        { 3.0f, 2.0f, 4.0f }, 0.8f, 0.12f, halfPi
    };
    const gbphysics::Vec3 narrowSeatPosition = gbavatar::SeatRootPosition(narrowSeat);
    Require(gbavatar::IsSeatContact(narrowSeatPosition, true, narrowSeat),
        "A narrow seat placed its seated player outside the surface footprint.");

    gbphysics::Vec3 outsidePosition = seatedPosition;
    outsidePosition.z += seat.halfWidth + 0.2f;
    Require(!gbavatar::IsAtSeat(outsidePosition, seat),
        "A player outside a rotated seat footprint was detected as seated.");

    gbavatar::AvatarController local;
    local.grounded = true;
    local.velocity = { 16.0f, 0.0f, 0.0f };
    local.SetSitting(true);
    for (int step = 0; step < 60; ++step) local.UpdateAvatarAnimation(1.0f / 60.0f);
    Require(std::abs(local.LimbRotations()[0] - gbavatar::kSittingPose[0]) < 0.01f &&
        std::abs(local.LimbRotations()[1] - gbavatar::kSittingPose[1]) < 0.01f &&
        std::abs(local.LimbRotations()[2] - gbavatar::kSittingPose[2]) < 0.01f &&
        std::abs(local.LimbRotations()[3] - gbavatar::kSittingPose[3]) < 0.01f,
        "The local avatar did not blend into the seated arms-forward pose.");
    const gbavatar::SeatSurface renderSeat{
        { 0.0f, 2.0f, 0.0f }, 0.8f, 0.8f, 0.0f
    };
    const gbphysics::Vec3 renderPosition = gbavatar::SeatRootPosition(renderSeat);
    const DirectX::XMFLOAT3 avatarPosition{
        renderPosition.x,
        renderPosition.y - gbavatar::kSittingRenderOffsetY,
        renderPosition.z
    };
    const gbavatar::AppearanceColors appearance{};
    const gbavatar::RenderInstances seatedInstances =
        gbavatar::BuildRenderInstances(
            gbavatar::kR6Definition,
            avatarPosition,
            renderSeat.facing,
            local.LimbRotations(),
            appearance);
    const auto leftLeg = seatedInstances[gbavatar::PartIndex(gbavatar::PartId::LeftLeg)];
    const auto rightLeg = seatedInstances[gbavatar::PartIndex(gbavatar::PartId::RightLeg)];
    const auto leftArm = seatedInstances[gbavatar::PartIndex(gbavatar::PartId::LeftArm)];
    const auto rightArm = seatedInstances[gbavatar::PartIndex(gbavatar::PartId::RightArm)];
    Require(MinimumWorldY(leftLeg.world) >= renderSeat.topCenter.y - 0.02f &&
        MinimumWorldY(rightLeg.world) >= renderSeat.topCenter.y - 0.02f,
        "A seated leg penetrated below the seat surface.");
    Require(leftLeg.world._43 > renderPosition.z + 0.25f &&
        rightLeg.world._43 > renderPosition.z + 0.25f &&
        leftArm.world._43 > renderPosition.z + 0.1f &&
        rightArm.world._43 > renderPosition.z + 0.1f,
        "The seated limbs were not rendered forward of the avatar.");
    local.SetSitting(false);
    local.velocity = {};
    for (int step = 0; step < 60; ++step) local.UpdateAvatarAnimation(1.0f / 60.0f);
    Require(std::all_of(local.LimbRotations().begin(), local.LimbRotations().end(),
        [](float rotation) { return std::abs(rotation) < 0.01f; }),
        "The local avatar did not blend back to idle after standing.");

    gbavatar::RemoteAvatarAnimator remote;
    remote.PushSnapshot(seatedPosition.x, seatedPosition.y, seatedPosition.z, halfPi, true);
    remote.SetSitting(true);
    std::array<float, 4> pose{};
    for (int step = 0; step < 60; ++step) pose = remote.Update(1.0f / 60.0f);
    Require(std::abs(pose[0] - gbavatar::kSittingPose[0]) < 0.01f &&
        std::abs(pose[2] - gbavatar::kSittingPose[2]) < 0.01f,
        "The remote avatar did not blend into the seated pose.");
}

void TestRemoteAvatarAnimatesMovementAndSettlesWhenStopped() {
    gbavatar::RemoteAvatarAnimator animator;
    constexpr float frame = 1.0f / 60.0f;
    float x = 0.0f;
    std::array<float, 4> pose{};
    for (int step = 0; step < 120; ++step) {
        if (step % 3 == 0) {
            x += 7.5f * frame * 3.0f;
            animator.PushSnapshot(x, 0.0f, 0.0f, 0.0f, true);
        }
        pose = animator.Update(frame);
    }
    Require(std::any_of(pose.begin(), pose.end(), [](float rotation) {
        return std::abs(rotation) > 0.05f;
    }), "A moving remote avatar did not receive a walk-cycle pose.");

    for (int step = 0; step < 60; ++step) {
        if (step % 3 == 0) animator.PushSnapshot(x, 0.0f, 0.0f, 0.0f, true);
        pose = animator.Update(frame);
    }
    Require(std::all_of(pose.begin(), pose.end(), [](float rotation) {
        return std::abs(rotation) < 0.01f;
    }), "A stopped remote avatar did not blend back to its idle pose.");
}

void TestRemoteAvatarTransformSmoothingAndTeleport() {
    gbavatar::RemoteAvatarAnimator animator;
    constexpr float frame = 1.0f / 60.0f;
    animator.PushSnapshot(0.0f, 0.0f, 0.0f, 3.1f, true);
    animator.Update(frame);

    animator.PushSnapshot(1.0f, 0.0f, 0.0f, -3.1f, true);
    animator.Update(frame);
    const auto& moving = animator.RenderTransform();
    Require(moving.x == 0.0f,
        "The interpolation buffer did not hold the prior network sample.");
    for (int step = 0; step < 10; ++step) animator.Update(frame);
    Require(animator.RenderTransform().x > 0.0f &&
        animator.RenderTransform().x < 1.0f,
        "A remote position update was not interpolated from buffered samples.");
    Require(std::abs(animator.RenderTransform().facing) > 3.0f,
        "Remote facing interpolation took the long path across the angle wrap.");

    for (int step = 0; step < 60; ++step) animator.Update(frame);
    Require(std::abs(animator.RenderTransform().x - 1.0f) < 0.001f,
        "The smoothed remote avatar did not converge to its network position.");

    animator.PushSnapshot(30.0f, 0.0f, 0.0f, 0.0f, true);
    Require(animator.RenderTransform().x == 30.0f,
        "A remote teleport was incorrectly smoothed across the world.");
}

void TestRemoteAvatarInterpolationAdaptsToJitter() {
    gbavatar::RemoteAvatarAnimator animator;
    constexpr float frame = 1.0f / 60.0f;
    animator.PushSnapshot(0.0f, 0.0f, 0.0f, 0.0f, true);
    for (int sample = 1; sample <= 5; ++sample) {
        for (int step = 0; step < 3; ++step) animator.Update(frame);
        animator.PushSnapshot(static_cast<float>(sample), 0.0f, 0.0f, 0.0f, true);
    }
    const double steadyDelay = animator.InterpolationDelay();

    for (int step = 0; step < 9; ++step) animator.Update(frame);
    animator.PushSnapshot(6.0f, 0.0f, 0.0f, 0.0f, true);
    Require(animator.InterpolationDelay() > steadyDelay,
        "The remote interpolation buffer did not grow after a delayed snapshot.");
    Require(animator.InterpolationDelay() <= 0.2,
        "The remote interpolation buffer exceeded its bounded maximum.");
}

void TestAvatarCapsuleFloorWallAndStepCollisions() {
    constexpr float frame = 1.0f / 60.0f;
    gbphysics::CollisionWorld wallWorld;
    const gbphysics::Aabb floor{
        { -20.0f, -1.0f, -20.0f },
        { 20.0f, 0.0f, 20.0f }
    };
    const gbphysics::Aabb wall{
        { 2.0f, 0.0f, -2.0f },
        { 2.2f, 5.0f, 2.0f }
    };
    wallWorld.Rebuild({ floor, wall });
    gbavatar::AvatarController avatar;
    avatar.Reset({ 0.0f, 5.0f, 0.0f });
    for (int step = 0; step < 120; ++step) {
        avatar.Update(frame, {}, wallWorld);
    }
    Require(avatar.grounded &&
        std::abs(avatar.position.y - gbavatar::kR6Definition.collisionHalfHeight) < 0.02f,
        "The avatar controller did not settle on the floor at its defined capsule height.");

    gbphysics::Input moveRight;
    moveRight.moveX = 1.0f;
    for (int step = 0; step < 60; ++step) {
        avatar.Update(frame, moveRight, wallWorld);
    }
    const float expectedWallContact =
        wall.minimum.x - gbavatar::kR6Definition.collisionRadius;
    Require(avatar.position.x <= expectedWallContact + 0.01f &&
        avatar.position.x >= expectedWallContact - 0.03f,
        "The avatar capsule penetrated the wall or stopped short of its defined radius.");

    gbphysics::CollisionWorld stepWorld;
    stepWorld.Rebuild({
        floor,
        { { 1.0f, 0.0f, -3.0f }, { 5.0f, 0.75f, 3.0f } }
    });
    gbavatar::AvatarController stepAvatar;
    stepAvatar.Reset({ 0.0f, 1.2f, 0.0f });
    for (int step = 0; step < 4; ++step) {
        stepAvatar.Update(frame, {}, stepWorld);
    }
    Require(stepAvatar.grounded,
        "The avatar controller did not settle before the step-up test.");
    for (int step = 0; step < 25; ++step) {
        stepAvatar.Update(frame, moveRight, stepWorld);
    }
    Require(stepAvatar.grounded && stepAvatar.position.x > 1.5f &&
        std::abs(stepAvatar.position.y -
            (gbavatar::kR6Definition.collisionHalfHeight + 0.75f)) < 0.02f,
        "The avatar controller failed to step onto a traversable low obstacle.");
}

void TestRendererBuildsStableInstances() {
    gbavatar::AppearanceColors colors{};
    for (size_t index = 0; index < colors.size(); ++index) {
        colors[index] = {
            static_cast<float>(index), 0.25f, 0.5f, 1.0f
        };
    }
    const gbavatar::RenderInstances instances = gbavatar::BuildRenderInstances(
        gbavatar::kR6Definition,
        { 2.0f, 3.0f, 4.0f },
        0.0f,
        { 0.0f, 0.0f, 0.0f, 0.0f },
        colors);
    const auto& torso = instances[gbavatar::PartIndex(gbavatar::PartId::Torso)];
    Require(std::abs(torso.world._41 - 2.0f) < 1e-5f &&
        std::abs(torso.world._42 - 2.85f) < 1e-5f &&
        std::abs(torso.world._43 - 4.0f) < 1e-5f,
        "The rendered avatar root transform changed.");
    const auto& face = instances[gbavatar::PartIndex(gbavatar::PartId::LeftEye)];
    Require(face.tint.x == static_cast<float>(
        gbavatar::ColorIndex(gbavatar::ColorSlot::Face)),
        "Facial parts did not use the appearance face-color slot.");
    Require(torso.surface.x == 0.55f,
        "Avatar render instances lost their existing surface settings.");

    const DirectX::XMMATRIX head = gbavatar::BuildAttachmentTransform(
        gbavatar::kR6Definition,
        gbavatar::PartId::Head,
        { 2.0f, 3.0f, 4.0f },
        0.0f,
        { 0.0f, 0.0f, 0.0f, 0.0f });
    Require(std::abs(head.r[3].m128_f32[1] - 3.401f) < 1e-4f,
        "The head attachment did not follow the rendered avatar root.");
    const DirectX::XMMATRIX movingArm = gbavatar::BuildAttachmentTransform(
        gbavatar::kR6Definition,
        gbavatar::PartId::LeftArm,
        { 2.0f, 3.0f, 4.0f },
        0.0f,
        { 0.0f, 0.0f, 0.5f, 0.0f });
    Require(std::abs(movingArm.r[3].m128_f32[0] - 1.49f) < 1e-5f &&
        std::abs(movingArm.r[3].m128_f32[1] - 3.19f) < 1e-5f,
        "An arm attachment did not follow its animated pivot.");
}

void TestEquipmentPayloadValidationAndIsolation() {
    const gbavatar::EquipmentParseResult absent =
        gbavatar::ParseEquipment(nullptr);
    Require(absent.items.empty() && absent.warnings.empty(),
        "A project without equipment did not preserve the base-avatar path.");

    const gbjson::Value payload = gbjson::Parser(
        R"({"version":1,"items":[
            {"id":101,"type":"hat","data":{"attach":"head","color":"#FF8800","scale":1.5}},
            {"id":202,"type":"gear","data":{"attach":"rightArm","offset":{"x":0.1,"y":0.2,"z":0},"rotation":{"y":0.5}}},
            {"id":303,"type":"accessory","data":{"attach":"unknown"}},
            {"id":404,"type":"hat","data":{"attach":"head"}}
        ]})"
    ).Parse();
    const gbavatar::EquipmentParseResult parsed =
        gbavatar::ParseEquipment(&payload);
    Require(parsed.items.size() == 2 && parsed.warnings.size() == 2,
        "Invalid or duplicate equipment items were not isolated from valid slots.");
    Require(parsed.items[0].id == 101 &&
        parsed.items[0].slot == gbavatar::EquipmentSlot::Hat &&
        parsed.items[0].attachTo == gbavatar::PartId::Head &&
        parsed.items[0].scale.x == 1.5f &&
        parsed.items[0].color == "#FF8800",
        "Hat equipment fields were not parsed from the launcher contract.");
    Require(parsed.items[1].id == 202 &&
        parsed.items[1].slot == gbavatar::EquipmentSlot::Gear &&
        parsed.items[1].attachTo == gbavatar::PartId::RightArm &&
        std::abs(parsed.items[1].offset.y - 0.2f) < 1e-6f &&
        std::abs(parsed.items[1].rotation.y - 0.5f) < 1e-6f,
        "Gear attachment transforms were not preserved.");

    const gbjson::Value malformed = gbjson::Parser(
        R"({"version":1,"items":[
            {"id":505,"type":"hat","data":{"attach":"head","scale":[1,2,3]}},
            {"id":606,"type":"shirt","data":{"color":"#00AAFF"}},
            {"id":707,"type":"accessory","data":{"modelFormat":"obj","modelData":"AQID"}}
        ]})"
    ).Parse();
    const gbavatar::EquipmentParseResult isolated =
        gbavatar::ParseEquipment(&malformed);
    Require(isolated.items.size() == 1 && isolated.items[0].id == 606 &&
        isolated.warnings.size() == 2,
        "A malformed item's transform broke a separate valid clothing slot.");

    const gbjson::Value invalidRoot = gbjson::Parser(R"([])").Parse();
    Require(gbavatar::ParseEquipment(&invalidRoot).items.empty(),
        "A non-object equipment payload was accepted.");
}

} // namespace

int main() {
    try {
        TestDefinitionAndAttachments();
        TestControllerKeepsPhysicsAndOwnsPose();
        TestSeatContactAndLocalAndRemoteSittingPoses();
        TestRemoteAvatarAnimatesMovementAndSettlesWhenStopped();
        TestRemoteAvatarTransformSmoothingAndTeleport();
        TestRemoteAvatarInterpolationAdaptsToJitter();
        TestAvatarCapsuleFloorWallAndStepCollisions();
        TestRendererBuildsStableInstances();
        TestEquipmentPayloadValidationAndIsolation();
    } catch (const std::exception& error) {
        std::cerr << "Avatar system test failed: " << error.what() << '\n';
        return 1;
    }
    std::cout << "Avatar system tests passed.\n";
    return 0;
}
