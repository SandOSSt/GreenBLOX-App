#include "../game_physics.h"
#include "../dynamic_physics.h"
#include "../fixed_timestep.h"
#include "../terrain_seams.h"
#include "../camera_collision.h"
#include "../camera_framing.h"
#include "../animation_math.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <DirectXMath.h>
#include <iostream>
#include <limits>
#include <memory>
#include <stdexcept>
#include <vector>

namespace {

void Require(bool condition, const char* message) {
    if (!condition) throw std::runtime_error(message);
}

void TestDynamicBodyRotationMatchesRenderer() {
    const gbphysics::Vec3 initialRotation{ 0.47f, -0.83f, 0.29f };
    const auto getRenderAxes = [](gbphysics::Vec3 rotation) {
        const DirectX::XMMATRIX renderRotation =
            DirectX::XMMatrixRotationRollPitchYaw(rotation.x, rotation.y, rotation.z);
        std::array<gbphysics::Vec3, 3> renderAxes{};
        const std::array<DirectX::XMVECTOR, 3> localAxes{
            DirectX::XMVectorSet(1.0f, 0.0f, 0.0f, 0.0f),
            DirectX::XMVectorSet(0.0f, 1.0f, 0.0f, 0.0f),
            DirectX::XMVectorSet(0.0f, 0.0f, 1.0f, 0.0f)
        };
        for (size_t axis = 0; axis < renderAxes.size(); ++axis) {
            DirectX::XMFLOAT3 transformed{};
            DirectX::XMStoreFloat3(&transformed, DirectX::XMVector3TransformNormal(
                localAxes[axis], renderRotation));
            renderAxes[axis] = { transformed.x, transformed.y, transformed.z };
        }
        return renderAxes;
    };
    const auto requireAxesMatch = [&getRenderAxes](gbphysics::Vec3 rotation) {
        const std::array<gbphysics::Vec3, 3> renderAxes = getRenderAxes(rotation);
        const gbphysics::DynamicBodyRotationBasis physicsAxes =
            gbphysics::GetDynamicBodyRotationBasis(rotation);
        const std::array<gbphysics::Vec3, 3> axes{
            physicsAxes.xAxis, physicsAxes.yAxis, physicsAxes.zAxis
        };
        for (size_t axis = 0; axis < axes.size(); ++axis) {
            Require(std::abs(axes[axis].x - renderAxes[axis].x) < 1e-4f &&
                std::abs(axes[axis].y - renderAxes[axis].y) < 1e-4f &&
                std::abs(axes[axis].z - renderAxes[axis].z) < 1e-4f,
                "Dynamic OBB axes diverged from the rendered transform.");
        }
        return renderAxes;
    };
    const std::array<gbphysics::Vec3, 3> initialRenderAxes =
        requireAxesMatch(initialRotation);

    gbphysics::DynamicBody probe;
    probe.position = { 0.0f, 4.0f, 0.0f };
    probe.rotation = initialRotation;
    probe.halfExtents = { 1.0f, 1.0f, 1.0f };
    gbphysics::Aabb probeCollider = gbphysics::DynamicBodyBounds(probe);
    probeCollider.shape = gbphysics::ColliderShape::OrientedBox;
    probeCollider.orientedCenter = probe.position;
    probeCollider.orientedAxes = {
        initialRenderAxes[0], initialRenderAxes[1], initialRenderAxes[2]
    };
    probeCollider.orientedHalfExtents = probe.halfExtents;
    const gbphysics::Vec3 playerCenter{
        probe.position.x + initialRenderAxes[0].x * 1.3f,
        probe.position.y + initialRenderAxes[0].y * 1.3f,
        probe.position.z + initialRenderAxes[0].z * 1.3f
    };
    const auto playerContact = gbphysics::CapsuleOrientedBoxContact(
        probeCollider, playerCenter, 0.45f, 1.2f);
    Require(playerContact &&
        playerContact->normal.x * initialRenderAxes[0].x +
            playerContact->normal.y * initialRenderAxes[0].y +
            playerContact->normal.z * initialRenderAxes[0].z > 0.8f,
        "The player contact normal did not match the rendered compound-rotation face.");
    probeCollider.entityId = 73;
    probeCollider.dynamicBody = true;
    probeCollider.mass = 2.0f;
    gbphysics::CollisionWorld playerWorld;
    playerWorld.Rebuild({
        { { -20.0f, playerCenter.y - 2.2f, -20.0f },
          { 20.0f, playerCenter.y - 1.2f, 20.0f } }
    });
    gbphysics::CollisionWorld dynamicWorld;
    dynamicWorld.Rebuild({ probeCollider });
    gbphysics::PlayerController player;
    player.Reset(playerCenter);
    player.grounded = true;
    const float horizontalLength = std::hypot(
        initialRenderAxes[0].x, initialRenderAxes[0].z);
    gbphysics::Input push;
    push.moveX = -initialRenderAxes[0].x / horizontalLength;
    push.moveZ = -initialRenderAxes[0].z / horizontalLength;
    player.Update(1.0f / 60.0f, push, playerWorld, std::nullopt, &dynamicWorld);
    Require(!player.BodyImpulses().empty(),
        "Player contact with a compound-rotated dynamic box produced no push.");
    const gbphysics::BodyImpulse& pushImpulse = player.BodyImpulses().front();
    Require(pushImpulse.contactNormal.x * playerContact->normal.x +
        pushImpulse.contactNormal.y * playerContact->normal.y +
        pushImpulse.contactNormal.z * playerContact->normal.z > 0.8f,
        "Dynamic-box push used a different normal from the rendered contact face.");

    gbphysics::CollisionWorld world;
    world.Rebuild({
        { { -20.0f, -1.0f, -20.0f }, { 20.0f, 0.0f, 20.0f } }
    });
    gbphysics::DynamicBody body;
    body.position = { 0.0f, 5.0f, 0.0f };
    body.rotation = initialRotation;
    body.halfExtents = { 1.0f, 0.6f, 0.25f };
    body.mass = 2.0f;
    body.friction = 0.9f;
    gbphysics::DynamicBodyWorld simulation;
    for (int frame = 0; frame < 180; ++frame) {
        Require(simulation.Step(body, 1.0f / 60.0f, world),
            "A rotated body could not complete its renderer-alignment step.");
        const std::array<gbphysics::Vec3, 3> renderAxes =
            requireAxesMatch(body.rotation);
        const gbphysics::Vec3 h = body.halfExtents;
        const gbphysics::Vec3 expectedBounds{
            std::abs(renderAxes[0].x) * h.x + std::abs(renderAxes[1].x) * h.y +
                std::abs(renderAxes[2].x) * h.z,
            std::abs(renderAxes[0].y) * h.x + std::abs(renderAxes[1].y) * h.y +
                std::abs(renderAxes[2].y) * h.z,
            std::abs(renderAxes[0].z) * h.x + std::abs(renderAxes[1].z) * h.y +
                std::abs(renderAxes[2].z) * h.z
        };
        const gbphysics::Vec3 proxyBounds =
            gbphysics::DynamicBodyWorldHalfExtents(body);
        Require(std::abs(expectedBounds.x - proxyBounds.x) < 1e-4f &&
            std::abs(expectedBounds.y - proxyBounds.y) < 1e-4f &&
            std::abs(expectedBounds.z - proxyBounds.z) < 1e-4f,
            "The dynamic broadphase bounds diverged from the rendered box.");
    }
    const float groundSeparation = body.position.y -
        gbphysics::DynamicBodyWorldHalfExtents(body).y;
    Require(groundSeparation > -0.05f && groundSeparation < 0.12f,
        "The rotated dynamic body did not settle on the visible floor plane.");
}

gbphysics::TerrainSurface MakeSlopedTerrain();

void TestOrientedBoxCollisionPrecision() {
    constexpr float diagonal = 0.70710678118f;
    gbphysics::Aabb box;
    box.minimum = { -1.5f, 0.0f, -1.5f };
    box.maximum = { 1.5f, 5.0f, 1.5f };
    box.shape = gbphysics::ColliderShape::OrientedBox;
    box.orientedCenter = { 0.0f, 2.5f, 0.0f };
    box.orientedAxes = {
        gbphysics::Vec3{ diagonal, 0.0f, diagonal },
        gbphysics::Vec3{ 0.0f, 1.0f, 0.0f },
        gbphysics::Vec3{ -diagonal, 0.0f, diagonal }
    };
    box.orientedHalfExtents = { 2.0f, 2.5f, 0.1f };

    Require(!gbphysics::CapsuleOrientedBoxContact(box, { 1.2f, 1.2f, -1.2f }, 0.45f, 1.2f),
        "A rotated thin box collided with a player outside its actual oriented bounds.");
    Require(gbphysics::CapsuleOrientedBoxContact(
            box, { 0.0f, 1.2f, 0.0f }, 0.45f, 1.2f).has_value(),
        "A player intersecting a rotated box was not detected.");

    gbphysics::CollisionWorld world;
    world.Rebuild({
        { { -20.0f, -1.0f, -20.0f }, { 20.0f, 0.0f, 20.0f } },
        box
    });
    gbphysics::PlayerController player;
    player.Reset({ 1.2f, 1.2f, -1.2f });
    for (int frame = 0; frame < 4; ++frame) player.Update(1.0f / 60.0f, {}, world);
    Require(std::abs(player.position.x - 1.2f) < 0.01f,
        "The rotated box broadphase displaced a player outside the actual box.");

    gbphysics::Input move;
    move.moveX = -1.0f;
    for (int frame = 0; frame < 7; ++frame) player.Update(1.0f / 60.0f, move, world);
    const float localZ =
        (player.position.x * -diagonal) + (player.position.z * diagonal);
    Require(localZ < -0.45f &&
        !gbphysics::CapsuleOrientedBoxContact(
            box, player.position, gbphysics::PlayerController::HalfWidth(),
            gbphysics::PlayerController::HalfHeight()),
        "The player crossed or penetrated the actual surface of the rotated box.");
}

void TestPlayerPushesRotatedDynamicBoxes() {
    constexpr float angle = 0.78539816339f;
    constexpr float diagonal = 0.70710678118f;
    const auto measurePush = [](float mass) {
        gbphysics::CollisionWorld staticWorld;
        staticWorld.Rebuild({
            { { -20.0f, -1.0f, -20.0f }, { 20.0f, 0.0f, 20.0f } }
        });

        const gbphysics::Vec3 center{ 0.0f, 2.0f, 0.0f };
        const gbphysics::Vec3 normal{ diagonal, 0.0f, diagonal };
        gbphysics::Aabb body{
            { -2.0f, 0.5f, -2.0f }, { 2.0f, 3.5f, 2.0f }
        };
        body.shape = gbphysics::ColliderShape::OrientedBox;
        body.orientedCenter = center;
        body.orientedAxes = {{
            { std::cos(angle), 0.0f, -std::sin(angle) },
            { 0.0f, 1.0f, 0.0f },
            { std::sin(angle), 0.0f, std::cos(angle) }
        }};
        body.orientedHalfExtents = { 2.0f, 1.5f, 0.2f };
        body.entityId = 72;
        body.dynamicBody = true;
        body.mass = mass;

        const gbphysics::Vec3 extent = gbphysics::DynamicBodyWorldHalfExtents(
            gbphysics::DynamicBody{
                .rotation = { 0.0f, angle, 0.0f },
                .halfExtents = body.orientedHalfExtents
            });
        body.minimum = { center.x - extent.x, center.y - extent.y, center.z - extent.z };
        body.maximum = { center.x + extent.x, center.y + extent.y, center.z + extent.z };

        gbphysics::CollisionWorld dynamicWorld;
        dynamicWorld.Rebuild({ body });
        gbphysics::PlayerController player;
        player.Reset({
            center.x + normal.x * 0.75f,
            1.2f,
            center.z + normal.z * 0.75f
        });
        player.grounded = true;
        gbphysics::Input push;
        push.moveX = -diagonal;
        push.moveZ = -diagonal;
        player.Update(1.0f / 60.0f, push, staticWorld, std::nullopt, &dynamicWorld);
        Require(!player.BodyImpulses().empty(),
            "Player collision with a rotated dynamic box produced no push impulse.");
        const gbphysics::BodyImpulse& impulse = player.BodyImpulses().front();
        Require(impulse.bodyEntityId == 72 &&
            impulse.impulse.x < 0.0f && impulse.impulse.z < 0.0f,
            "Rotated-box impulse did not follow the actual contact normal.");
        Require(std::abs(impulse.angularImpulse.x) > 0.01f ||
            std::abs(impulse.angularImpulse.z) > 0.01f,
            "Off-center player contact did not produce angular impulse.");
        Require(std::abs(impulse.contactNormal.x - diagonal) < 0.02f &&
            std::abs(impulse.contactNormal.z - diagonal) < 0.02f,
            "Rotated-box contact normal was not reported.");
        const float contactDistance =
            (impulse.contactPoint.x - center.x) * normal.x +
            (impulse.contactPoint.z - center.z) * normal.z;
        Require(contactDistance > 0.15f && contactDistance < 0.45f &&
            impulse.contactPoint.y > 0.8f && impulse.contactPoint.y < 1.7f,
            "Rotated-box contact point was not on the capsule/box contact region.");
        return std::sqrt(
            impulse.impulse.x * impulse.impulse.x +
            impulse.impulse.y * impulse.impulse.y +
            impulse.impulse.z * impulse.impulse.z);
    };

    const float lightBodyImpulse = measurePush(1.0f);
    const float heavyBodyImpulse = measurePush(10.0f);
    Require(heavyBodyImpulse > lightBodyImpulse * 3.5f,
        "Player push response did not scale with the dynamic body's mass.");
}

void TestFixedStepAccumulator() {
    constexpr float step = 1.0f / 60.0f;
    gbphysics::FixedStepAccumulator accumulator;
    accumulator.AddFrameTime(step * 0.5f, step, 4);
    Require(!accumulator.HasStep(step),
        "Fixed-step accumulator advanced before a full simulation step elapsed.");
    accumulator.AddFrameTime(step * 0.5f, step, 4);
    Require(accumulator.HasStep(step),
        "Fixed-step accumulator did not retain fractional frame time.");
    accumulator.CompleteStep(step);
    Require(!accumulator.HasStep(step) && accumulator.Remainder() < 1e-6f,
        "Fixed-step accumulator did not consume exactly one completed step.");

    accumulator.AddFrameTime(step * 2.5f, step, 4);
    size_t steps = 0;
    while (accumulator.HasStep(step)) {
        accumulator.CompleteStep(step);
        ++steps;
    }
    Require(steps == 2 && accumulator.Remainder() > step * 0.49f &&
        accumulator.Remainder() < step * 0.51f,
        "Fixed-step accumulator did not preserve the fractional remainder.");

    accumulator.AddFrameTime(1.0f, step, 4);
    steps = 0;
    while (accumulator.HasStep(step)) {
        accumulator.CompleteStep(step);
        ++steps;
    }
    Require(steps == 4 && accumulator.Remainder() < 1e-6f,
        "Fixed-step accumulator exceeded or missed its catch-up step cap.");

    const float remainderBeforeInvalidTime = accumulator.Remainder();
    accumulator.AddFrameTime(1.0f, step, 0);
    accumulator.AddFrameTime(-1.0f, step, 4);
    accumulator.AddFrameTime(
        std::numeric_limits<float>::infinity(), step, 4);
    Require(!accumulator.HasStep(step) &&
        std::abs(accumulator.Remainder() - remainderBeforeInvalidTime) < 1e-7f,
        "Fixed-step accumulator accepted invalid frame times or a zero step cap.");
}

void TestDynamicBodyPhysics() {
    gbphysics::CollisionWorld world;
    world.Rebuild({
        { { -20.0f, -1.0f, -20.0f }, { 20.0f, 0.0f, 20.0f } },
        { { 2.0f, 0.0f, -4.0f }, { 3.0f, 5.0f, 4.0f } }
    });
    gbphysics::DynamicBodyWorld simulation;
    gbphysics::DynamicBody body;
    body.position = { 0.0f, 10.0f, 0.0f };
    for (int frame = 0; frame < 300; ++frame) {
        Require(simulation.Step(body, 1.0f / 60.0f, world),
            "Dynamic-body simulation rejected a valid step.");
    }
    Require(body.grounded && std::abs(body.position.y - 0.5f) < 0.01f,
        "Dynamic body did not fall and settle on the static floor.");
    Require(body.velocity.y == 0.0f, "Settled dynamic body retained vertical velocity.");

    gbphysics::DynamicBody dynamicWedge;
    dynamicWedge.wedge = true;
    dynamicWedge.position = { 8.0f, 8.0f, 8.0f };
    for (int frame = 0; frame < 300; ++frame) {
        Require(simulation.Step(dynamicWedge, 1.0f / 60.0f, world),
            "Dynamic-body simulation rejected a convex Wedge step.");
    }
    Require(dynamicWedge.grounded &&
        std::abs(dynamicWedge.position.y - 0.5f) < 0.04f,
        "Dynamic-body adapter did not preserve the Wedge shape through simulation.");

    gbphysics::CollisionWorld edgeWorld;
    edgeWorld.Rebuild({
        { { -0.5f, -1.0f, -5.0f }, { 0.5f, 0.0f, 5.0f } }
    });
    gbphysics::DynamicBody edgeBody;
    edgeBody.position = { 0.65f, 1.0f, 0.0f };
    edgeBody.halfExtents = { 0.25f, 1.0f, 0.25f };
    for (int frame = 0; frame < 240; ++frame) {
        Require(simulation.Step(edgeBody, 1.0f / 60.0f, edgeWorld),
            "Dynamic-body simulation rejected an edge-tipping step.");
    }
    Require(std::abs(edgeBody.rotation.z) > 0.05f,
        "A dynamic body whose center of mass passed the support edge did not tip.");

    gbphysics::DynamicBody stableBody;
    stableBody.position = { 0.0f, 0.5f, 0.0f };
    for (int frame = 0; frame < 120; ++frame) {
        Require(simulation.Step(stableBody, 1.0f / 60.0f, world),
            "Dynamic-body simulation rejected a stable-support step.");
    }
    Require(std::abs(stableBody.rotation.z) < 0.001f,
        "A centered body tipped while fully supported.");

    gbphysics::DynamicBody offCenterBody;
    Require(simulation.ApplyImpulseAtPoint(
            offCenterBody, { 10.0f, 0.0f, 0.0f }, { 0.0f, 0.5f, 0.0f }) &&
        std::isfinite(offCenterBody.angularVelocity.z) &&
        std::abs(offCenterBody.angularVelocity.z) > 0.1f,
        "An off-center impulse did not produce angular velocity.");

    gbphysics::DynamicBody wedgeImpulseBody;
    wedgeImpulseBody.wedge = true;
    Require(simulation.ApplyImpulseAtPoint(
            wedgeImpulseBody, { 0.0f, 1.0f, 0.0f }, wedgeImpulseBody.position) &&
        std::abs(wedgeImpulseBody.angularVelocity.z + 1.5f) < 0.02f,
        "A dynamic Wedge impulse ignored its offset center of mass or inertia.");

    gbphysics::DynamicBody airborneSpin;
    airborneSpin.position = { 8.0f, 20.0f, 8.0f };
    airborneSpin.useGravity = false;
    airborneSpin.angularVelocity.z = 6.0f;
    for (int frame = 0; frame < 360; ++frame) {
        Require(simulation.Step(airborneSpin, 1.0f / 60.0f, world),
            "Dynamic-body simulation rejected an angular-damping step.");
    }
    Require(airborneSpin.angularVelocity.z < 6.0f &&
        airborneSpin.angularVelocity.z > 3.0f,
        "Angular damping behaved incorrectly for a body without contact.");

    gbphysics::DynamicBody incrementalSpin;
    incrementalSpin.position = { 8.0f, 20.0f, 8.0f };
    incrementalSpin.useGravity = false;
    incrementalSpin.rotation.z = 0.3f;
    incrementalSpin.angularVelocity.z = 1.0f;
    Require(simulation.Step(incrementalSpin, 0.02f, world) &&
        std::abs(incrementalSpin.rotation.z - 0.32f) < 0.001f,
        "Quaternion rotation integration drifted for a single-axis spin.");

    gbphysics::DynamicBody groundedSpin;
    groundedSpin.position = { 0.0f, 0.5f, 0.0f };
    groundedSpin.angularVelocity.y = 6.0f;
    for (int frame = 0; frame < 120; ++frame) {
        Require(simulation.Step(groundedSpin, 1.0f / 60.0f, world),
            "Dynamic-body simulation rejected grounded angular damping.");
    }
    Require(groundedSpin.grounded && std::abs(groundedSpin.angularVelocity.y) < 0.1f,
        "Ground friction did not damp rotation around the vertical axis.");

    gbphysics::CollisionWorld terrainWorld;
    terrainWorld.Rebuild({}, { MakeSlopedTerrain() });
    gbphysics::DynamicBody terrainBody;
    terrainBody.position = { -4.0f, 8.0f, 0.0f };
    for (int frame = 0; frame < 300; ++frame) {
        Require(simulation.Step(terrainBody, 1.0f / 60.0f, terrainWorld),
            "Dynamic-body simulation rejected terrain contact.");
    }
    const gbphysics::DynamicBodyRotationBasis terrainBasis =
        gbphysics::GetDynamicBodyRotationBasis(terrainBody.rotation);
    bool stayedAboveTerrain = true;
    for (float x : { -1.0f, 1.0f }) {
        for (float y : { -1.0f, 1.0f }) {
            for (float z : { -1.0f, 1.0f }) {
                const gbphysics::Vec3 vertex{
                    terrainBody.position.x +
                        terrainBasis.xAxis.x * terrainBody.halfExtents.x * x +
                        terrainBasis.yAxis.x * terrainBody.halfExtents.y * y +
                        terrainBasis.zAxis.x * terrainBody.halfExtents.z * z,
                    terrainBody.position.y +
                        terrainBasis.xAxis.y * terrainBody.halfExtents.x * x +
                        terrainBasis.yAxis.y * terrainBody.halfExtents.y * y +
                        terrainBasis.zAxis.y * terrainBody.halfExtents.z * z,
                    terrainBody.position.z +
                        terrainBasis.xAxis.z * terrainBody.halfExtents.x * x +
                        terrainBasis.yAxis.z * terrainBody.halfExtents.y * y +
                        terrainBasis.zAxis.z * terrainBody.halfExtents.z * z
                };
                float height = 0.0f;
                if (terrainWorld.SampleTerrainHeight(vertex.x, vertex.z, height) &&
                    vertex.y < height - 0.02f) stayedAboveTerrain = false;
            }
        }
    }
    Require(stayedAboveTerrain,
        "A dynamic body passed through the terrain heightfield.");

    gbphysics::DynamicBody fastTerrainBody;
    fastTerrainBody.position = { -4.0f, 1.0f, 0.0f };
    fastTerrainBody.velocity.y = -100.0f;
    fastTerrainBody.halfExtents = { 0.001f, 0.001f, 0.001f };
    const bool fastTerrainStep = simulation.Step(fastTerrainBody, 0.05f, terrainWorld);
    float fastTerrainHeight = 0.0f;
    const bool sampledFastTerrain = terrainWorld.SampleTerrainHeight(
        fastTerrainBody.position.x, fastTerrainBody.position.z, fastTerrainHeight);
    Require(fastTerrainStep &&
        fastTerrainBody.grounded &&
        sampledFastTerrain &&
        std::abs(fastTerrainBody.position.y - fastTerrainHeight - 0.001f) < 0.005f,
        "A fast, thin body tunneled through a Terrain heightfield.");

    gbphysics::CollisionWorld thinWallWorld;
    thinWallWorld.Rebuild({
        { { 1.0f, 0.0f, -1.0f }, { 1.001f, 20.0f, 1.0f } }
    });
    gbphysics::DynamicBody fastBody;
    fastBody.position = { 0.0f, 10.0f, 0.0f };
    fastBody.velocity.x = 100.0f;
    fastBody.useGravity = false;
    fastBody.halfExtents = { 0.001f, 0.001f, 0.001f };
    const bool fastWallStep = simulation.Step(fastBody, 0.05f, thinWallWorld);
    Require(fastWallStep &&
        fastBody.position.x < 1.0f && fastBody.velocity.x == 0.0f,
        "A fast, thin body tunneled through a narrow static collider.");

    gbphysics::DynamicBody floatingBody;
    floatingBody.position = { 8.0f, 20.0f, 8.0f };
    floatingBody.useGravity = false;
    Require(simulation.Step(floatingBody, 1.0f / 60.0f, world) &&
        floatingBody.position.y == 20.0f && floatingBody.velocity.y == 0.0f,
        "A body with gravity disabled did not remain stationary.");

    body.velocity.x = 20.0f;
    for (int frame = 0; frame < 60; ++frame) {
        simulation.Step(body, 1.0f / 60.0f, world);
    }
    Require(body.position.x <= 1.5f && body.velocity.x == 0.0f,
        "Dynamic body passed through a static wall.");

    body.mass = 2.0f;
    Require(simulation.ApplyImpulse(body, { 4.0f, 0.0f, 0.0f }) &&
        std::abs(body.velocity.x - 2.0f) < 0.001f,
        "Dynamic-body impulse did not account for mass.");
    const gbphysics::Vec3 beforeZeroStep = body.position;
    Require(simulation.Step(body, 0.0f, world) &&
        body.position.x == beforeZeroStep.x && body.position.y == beforeZeroStep.y &&
        body.position.z == beforeZeroStep.z,
        "Dynamic-body simulation did not safely ignore a zero-duration frame.");
    Require(!simulation.Step(body, std::numeric_limits<float>::quiet_NaN(), world),
        "Dynamic-body simulation accepted a non-finite timestep.");
}

void TestDynamicBodyGravityAndGroundFriction() {
    gbphysics::DynamicBodyWorld simulation;
    gbphysics::CollisionWorld emptyWorld;
    emptyWorld.Rebuild({});
    gbphysics::DynamicBody fallingBody;
    fallingBody.position = { 0.0f, 1000.0f, 0.0f };
    for (int frame = 0; frame < 60; ++frame) {
        Require(simulation.Step(fallingBody, 1.0f / 60.0f, emptyWorld),
            "Dynamic-body free-fall step failed.");
    }
    const float fallDistance = 1000.0f - fallingBody.position.y;
    const float fallSpeed = -fallingBody.velocity.y;

    gbphysics::CollisionWorld floorWorld;
    floorWorld.Rebuild({
        { { -100.0f, -1.0f, -100.0f }, { 100.0f, 0.0f, 100.0f } }
    });
    gbphysics::DynamicBody slidingBody;
    slidingBody.position = { 0.0f, 0.5f, 0.0f };
    for (int frame = 0; frame < 60; ++frame) {
        Require(simulation.Step(slidingBody, 1.0f / 60.0f, floorWorld),
            "Dynamic-body friction setup step failed.");
    }
    slidingBody.velocity.x = 20.0f;
    for (int frame = 0; frame < 240; ++frame) {
        Require(simulation.Step(slidingBody, 1.0f / 60.0f, floorWorld),
            "Dynamic-body friction measurement step failed.");
    }
    const float slideDistance = slidingBody.position.x;
    std::cout << "Dynamic-body gravity/friction: 1s fall " << fallDistance
        << " studs, terminal step velocity " << fallSpeed
        << " studs/s; slide from 20 studs/s " << slideDistance << " studs.\n";
    Require(std::abs(fallSpeed - 76.0f) < 10.0f,
        "Dynamic-body gravity did not match the native player controller.");
    Require(slideDistance < 6.0f,
        "Dynamic-body ground friction was too weak at the native player gravity.");
}

void TestDynamicSphereUsesRoundContacts() {
    gbphysics::CollisionWorld world;
    world.Rebuild({
        { { -0.5f, -0.5f, -0.5f }, { 0.5f, 0.5f, 0.5f } }
    });

    gbphysics::DynamicBody sphere;
    sphere.position = { 0.9f, 0.0f, 0.9f };
    sphere.halfExtents = { 0.5f, 0.5f, 0.5f };
    sphere.sphere = true;
    sphere.useGravity = false;
    const gbphysics::Vec3 sphereBounds =
        gbphysics::DynamicBodyWorldHalfExtents(sphere);
    Require(std::abs(sphereBounds.x - 0.5f) < 1e-5f &&
        std::abs(sphereBounds.y - 0.5f) < 1e-5f &&
        std::abs(sphereBounds.z - 0.5f) < 1e-5f,
        "Dynamic sphere broadphase bounds did not use its radius.");
    gbphysics::DynamicBodyWorld sphereSimulation;
    Require(sphereSimulation.Step(sphere, 1.0f / 60.0f, world),
        "Dynamic sphere could not complete a collision step.");
    Require(sphereSimulation.GetDebugContacts().empty(),
        "A sphere touching only the box corner incorrectly collided like a cube.");

    gbphysics::DynamicBody box;
    box.position = sphere.position;
    box.halfExtents = sphere.halfExtents;
    box.useGravity = false;
    gbphysics::DynamicBodyWorld boxSimulation;
    Require(boxSimulation.Step(box, 1.0f / 60.0f, world),
        "Dynamic box comparison could not complete a collision step.");
    Require(!boxSimulation.GetDebugContacts().empty(),
        "The rounded-contact regression fixture did not overlap as a box.");
}

void TestDynamicBodyStackStability() {
    gbphysics::CollisionWorld world;
    world.Rebuild({
        { { -10.0f, -1.0f, -10.0f }, { 10.0f, 0.0f, 10.0f } }
    });
    gbphysics::DynamicBodyWorld simulation;
    std::vector<gbphysics::DynamicBody> bodies(5);
    std::vector<gbphysics::DynamicBody*> bodyPointers;
    bodyPointers.reserve(bodies.size());
    for (size_t index = 0; index < bodies.size(); ++index) {
        bodies[index].entityId = static_cast<uint64_t>(100 + index);
        bodies[index].position = {
            0.0f, 0.5f + static_cast<float>(index), 0.0f
        };
        bodyPointers.push_back(&bodies[index]);
    }

    for (int frame = 0; frame < 1200; ++frame) {
        Require(simulation.StepWorld(bodyPointers, 1.0f / 60.0f, world),
            "Dynamic-body stack simulation rejected a valid step.");
    }

    float maximumHeightError = 0.0f;
    float maximumHorizontalDrift = 0.0f;
    float maximumLinearSpeed = 0.0f;
    for (size_t index = 0; index < bodies.size(); ++index) {
        const gbphysics::DynamicBody& body = bodies[index];
        const float expectedHeight = 0.5f + static_cast<float>(index);
        maximumHeightError = std::max(
            maximumHeightError, std::abs(body.position.y - expectedHeight));
        maximumHorizontalDrift = std::max(
            maximumHorizontalDrift,
            std::sqrt(body.position.x * body.position.x +
                body.position.z * body.position.z));
        maximumLinearSpeed = std::max(
            maximumLinearSpeed,
            std::sqrt(body.velocity.x * body.velocity.x +
                body.velocity.y * body.velocity.y +
                body.velocity.z * body.velocity.z));
        Require(std::isfinite(body.position.x) && std::isfinite(body.position.y) &&
            std::isfinite(body.position.z) && std::isfinite(body.velocity.x) &&
            std::isfinite(body.velocity.y) && std::isfinite(body.velocity.z),
            "A dynamic body became non-finite in a long-lived stack.");
    }
    std::cout << "Dynamic-body stack (5 boxes, 20s): max height error "
        << maximumHeightError << " studs, drift " << maximumHorizontalDrift
        << " studs, speed " << maximumLinearSpeed << " studs/s.\n";
    Require(maximumHeightError < 0.15f && maximumHorizontalDrift < 0.1f &&
        maximumLinearSpeed < 0.2f,
        "A five-body dynamic stack did not remain stable.");
}

void TestDynamicBodyCollisionConservation() {
    gbphysics::CollisionWorld world;
    world.Rebuild({});
    gbphysics::DynamicBodyWorld simulation;

    gbphysics::DynamicBody heavyBody;
    heavyBody.position = { -1.5f, 0.5f, 0.0f };
    heavyBody.velocity.x = 8.0f;
    heavyBody.mass = 2.0f;
    heavyBody.friction = 0.0f;
    heavyBody.restitution = 0.0f;
    heavyBody.useGravity = false;
    gbphysics::DynamicBody lightBody;
    lightBody.position = { 1.5f, 0.5f, 0.0f };
    lightBody.mass = 1.0f;
    lightBody.friction = 0.0f;
    lightBody.restitution = 0.0f;
    lightBody.useGravity = false;
    std::vector<gbphysics::DynamicBody*> pair{ &heavyBody, &lightBody };
    const float initialMomentum =
        heavyBody.mass * heavyBody.velocity.x +
        lightBody.mass * lightBody.velocity.x;
    const float initialEnergy =
        0.5f * heavyBody.mass * heavyBody.velocity.x * heavyBody.velocity.x +
        0.5f * lightBody.mass * lightBody.velocity.x * lightBody.velocity.x;
    for (int frame = 0; frame < 120; ++frame) {
        Require(simulation.StepWorld(pair, 1.0f / 120.0f, world),
            "Unequal-mass collision simulation rejected a valid step.");
    }
    const float finalMomentum =
        heavyBody.mass * heavyBody.velocity.x +
        lightBody.mass * lightBody.velocity.x;
    const float finalEnergy =
        0.5f * heavyBody.mass * heavyBody.velocity.x * heavyBody.velocity.x +
        0.5f * lightBody.mass * lightBody.velocity.x * lightBody.velocity.x;
    std::cout << "Dynamic-body inelastic collision: momentum " << initialMomentum
        << " -> " << finalMomentum << ", energy " << initialEnergy
        << " -> " << finalEnergy << ".\n";
    Require(std::abs(finalMomentum - initialMomentum) < 0.5f &&
        heavyBody.velocity.x > 0.0f && lightBody.velocity.x > 0.0f &&
        std::abs(heavyBody.velocity.x - lightBody.velocity.x) < 0.5f,
        "An inelastic unequal-mass collision violated momentum transfer.");
    Require(finalEnergy <= initialEnergy * 1.05f,
        "An inelastic dynamic-body collision created kinetic energy.");
}

void TestDynamicBodyRestitutionAndFrameRate() {
    rp_world_desc referenceDesc = rp_world_desc_default();
    referenceDesc.gravity = { 0.0f, -76.0f, 0.0f };
    rp_world* referenceWorld = rp_world_create(&referenceDesc);
    Require(referenceWorld != nullptr,
        "Could not create the direct solver restitution reference world.");
    rp_body_desc referenceFloorDesc = rp_body_desc_default();
    referenceFloorDesc.size = { 40.0f, 2.0f, 40.0f };
    referenceFloorDesc.position = { 0.0f, -1.0f, 0.0f };
    referenceFloorDesc.anchored = 1;
    referenceFloorDesc.elasticity = 0.5f;
    const rp_body_id referenceFloor =
        rp_body_create(referenceWorld, &referenceFloorDesc);
    rp_body_desc referenceBodyDesc = rp_body_desc_default();
    referenceBodyDesc.size = { 1.0f, 1.0f, 1.0f };
    referenceBodyDesc.position = { 0.0f, 4.0f, 0.0f };
    referenceBodyDesc.elasticity = 0.5f;
    const rp_body_id referenceBody =
        rp_body_create(referenceWorld, &referenceBodyDesc);
    Require(referenceFloor != RP_INVALID_BODY &&
        referenceBody != RP_INVALID_BODY,
        "Could not create bodies for the direct solver restitution reference.");
    rp_body_set_velocity(referenceWorld, referenceBody, { 0.0f, -10.0f, 0.0f });
    bool referenceImpactSeen = false;
    float referenceReboundPeak = 0.0f;
    for (int frame = 0; frame < 60; ++frame) {
        rp_world_step(referenceWorld, 1.0f / 60.0f);
        const rp_vec3 position = rp_body_get_position(referenceWorld, referenceBody);
        if (position.y <= 0.55f) referenceImpactSeen = true;
        if (referenceImpactSeen) referenceReboundPeak =
            std::max(referenceReboundPeak, position.y);
    }
    rp_world_destroy(referenceWorld);
    std::cout << "Direct solver restitution reference: peak "
        << referenceReboundPeak << " studs.\n";

    gbphysics::CollisionWorld floorWorld;
    gbphysics::Aabb floor{
        { -20.0f, -1.0f, -20.0f }, { 20.0f, 0.0f, 20.0f }
    };
    floor.restitution = 0.5f;
    floorWorld.Rebuild({ floor });
    gbphysics::DynamicBodyWorld bounceSimulation;
    gbphysics::DynamicBody bouncingBody;
    bouncingBody.position = { 0.0f, 4.0f, 0.0f };
    bouncingBody.velocity.y = -10.0f;
    bouncingBody.friction = 0.0f;
    bouncingBody.restitution = 0.5f;
    bool impactSeen = false;
    bool bounceSeen = false;
    float velocityAtImpact = 0.0f;
    size_t contactsAtImpact = 0;
    float reboundPeak = 0.0f;
    for (int frame = 0; frame < 60; ++frame) {
        Require(bounceSimulation.Step(
                bouncingBody, 1.0f / 60.0f, floorWorld),
            "Dynamic-body restitution simulation rejected a valid step.");
        if (!impactSeen && bouncingBody.position.y <= 0.55f) {
            impactSeen = true;
            velocityAtImpact = bouncingBody.velocity.y;
            contactsAtImpact = bounceSimulation.GetDebugContacts().size();
        }
        if (bouncingBody.velocity.y > 0.1f) bounceSeen = true;
        if (impactSeen) reboundPeak = std::max(reboundPeak, bouncingBody.position.y);
    }
    std::cout << "Dynamic-body restitution 0.5: rebound peak "
        << reboundPeak << " studs, impact velocity " << velocityAtImpact
        << " studs/s, contact count " << contactsAtImpact
        << ", bounced " << bounceSeen << ".\n";
    Require(impactSeen && reboundPeak > 1.0f && reboundPeak < 2.0f,
        "Dynamic-body restitution did not produce a bounded rebound.");
    Require(std::abs(reboundPeak - referenceReboundPeak) < 0.15f,
        "Dynamic-body restitution diverged from the direct solver reference.");

    const auto simulateFreeFall = [](int framesPerSecond) {
        gbphysics::CollisionWorld emptyWorld;
        emptyWorld.Rebuild({});
        gbphysics::DynamicBodyWorld simulation;
        gbphysics::DynamicBody body;
        body.position = { 0.0f, 1000.0f, 0.0f };
        const float delta = 1.0f / static_cast<float>(framesPerSecond);
        for (int frame = 0; frame < framesPerSecond; ++frame) {
            if (!simulation.Step(body, delta, emptyWorld)) {
                throw std::runtime_error(
                    "Dynamic free-fall frame-rate comparison rejected a step.");
            }
        }
        return body;
    };
    const gbphysics::DynamicBody at30Hz = simulateFreeFall(30);
    const gbphysics::DynamicBody at60Hz = simulateFreeFall(60);
    const gbphysics::DynamicBody at120Hz = simulateFreeFall(120);
    const float maximumPositionDifference = std::max({
        std::abs(at30Hz.position.y - at60Hz.position.y),
        std::abs(at60Hz.position.y - at120Hz.position.y),
        std::abs(at30Hz.position.y - at120Hz.position.y)
    });
    const float maximumVelocityDifference = std::max({
        std::abs(at30Hz.velocity.y - at60Hz.velocity.y),
        std::abs(at60Hz.velocity.y - at120Hz.velocity.y),
        std::abs(at30Hz.velocity.y - at120Hz.velocity.y)
    });
    std::cout << "Dynamic-body 1s free-fall frame-rate variance: "
        << maximumPositionDifference << " studs, "
        << maximumVelocityDifference << " studs/s.\n";
    Require(maximumPositionDifference < 0.1f &&
        maximumVelocityDifference < 0.1f,
        "Dynamic-body free-fall changed with frame rate.");
}

void TestDynamicBodyOrientedAndHighSpeedContacts() {
    gbphysics::CollisionWorld orientedWallWorld;
    const gbphysics::Aabb orientedWall{
        { 2.0f, 0.0f, -5.0f }, { 2.1f, 5.0f, 5.0f }
    };
    orientedWallWorld.Rebuild({ orientedWall });
    gbphysics::DynamicBodyWorld orientedSimulation;
    gbphysics::DynamicBody orientedBody;
    orientedBody.position = { 0.0f, 2.0f, 0.0f };
    orientedBody.velocity.x = 30.0f;
    orientedBody.rotation.y = 0.78539816339f;
    orientedBody.halfExtents = { 1.0f, 0.5f, 0.25f };
    orientedBody.useGravity = false;
    for (int frame = 0; frame < 30; ++frame) {
        Require(orientedSimulation.Step(
                orientedBody, 1.0f / 60.0f, orientedWallWorld),
            "Rotated dynamic-body wall collision rejected a valid step.");
    }
    const float orientedExtentX =
        gbphysics::DynamicBodyWorldHalfExtents(orientedBody).x;
    std::cout << "Dynamic OBB wall stop: center x " << orientedBody.position.x
        << ", projected half extent " << orientedExtentX << ".\n";
    Require(orientedBody.position.x + orientedExtentX <= 2.02f &&
        std::abs(orientedBody.velocity.x) < 0.05f,
        "A rotated dynamic OBB crossed or penetrated a static wall.");

    gbphysics::CollisionWorld bounceWallWorld;
    gbphysics::Aabb bounceWall{
        { 2.0f, 0.0f, -2.0f }, { 2.1f, 20.0f, 2.0f }
    };
    bounceWall.restitution = 0.5f;
    bounceWallWorld.Rebuild({ bounceWall });
    gbphysics::DynamicBodyWorld bounceSimulation;
    gbphysics::DynamicBody fastBouncingBody;
    fastBouncingBody.position = { 0.0f, 10.0f, 0.0f };
    fastBouncingBody.velocity.x = 100.0f;
    fastBouncingBody.restitution = 0.5f;
    fastBouncingBody.useGravity = false;
    Require(bounceSimulation.Step(
            fastBouncingBody, 0.05f, bounceWallWorld),
        "High-speed restitution wall collision rejected a valid step.");
    std::cout << "High-speed dynamic wall bounce: x "
        << fastBouncingBody.position.x << ", vx "
        << fastBouncingBody.velocity.x << ".\n";
    Require(fastBouncingBody.position.x < 1.5f &&
        fastBouncingBody.velocity.x < -1.0f,
        "A fast restituting body tunneled through a static wall or failed to rebound.");
}

void TestFastDynamicBodiesDoNotCross() {
    gbphysics::CollisionWorld world;
    world.Rebuild({});
    gbphysics::DynamicBodyWorld simulation;
    gbphysics::DynamicBody left;
    left.position = { -5.0f, 10.0f, 0.0f };
    left.halfExtents = { 0.05f, 0.05f, 0.05f };
    left.velocity.x = 2000.0f;
    left.useGravity = false;
    left.friction = 0.0f;
    gbphysics::DynamicBody right;
    right.position = { 5.0f, 10.0f, 0.0f };
    right.halfExtents = { 0.05f, 0.05f, 0.05f };
    right.velocity.x = -2000.0f;
    right.useGravity = false;
    right.friction = 0.0f;
    const std::vector<gbphysics::DynamicBody*> bodies{ &left, &right };

    Require(simulation.StepWorld(bodies, 1.0f / 60.0f, world),
        "Fast dynamic-pair CCD test rejected a valid step.");
    Require(left.position.x < right.position.x &&
        left.velocity.x <= 0.1f && right.velocity.x >= -0.1f,
        "Dynamic bodies crossed through each other at the solver's maximum speed.");
}

void TestFastDynamicSphereDoesNotTunnelThroughStaticSphere() {
    gbphysics::Aabb staticSphere{
        { 0.5f, -0.5f, -0.5f }, { 1.5f, 0.5f, 0.5f }
    };
    staticSphere.shape = gbphysics::ColliderShape::Sphere;
    staticSphere.radius = 0.5f;
    staticSphere.segmentStart = { 1.0f, 0.0f, 0.0f };
    staticSphere.segmentEnd = staticSphere.segmentStart;

    gbphysics::CollisionWorld world;
    world.Rebuild({ staticSphere });
    gbphysics::DynamicBody sphere;
    sphere.position = { 0.0f, 0.0f, 0.0f };
    sphere.velocity.x = 100.0f;
    sphere.halfExtents = { 0.1f, 0.1f, 0.1f };
    sphere.sphere = true;
    sphere.useGravity = false;

    gbphysics::DynamicBodyWorld simulation;
    Require(simulation.Step(sphere, 0.05f, world),
        "Fast sphere/static sphere CCD rejected a valid step.");
    Require(sphere.position.x < 0.7f && std::abs(sphere.velocity.x) < 0.1f,
        "A fast dynamic sphere tunneled through a static sphere.");
}

void TestPlayerPushesDynamicSphere() {
    gbphysics::CollisionWorld staticWorld;
    staticWorld.Rebuild({
        { { -10.0f, -1.0f, -10.0f }, { 10.0f, 0.0f, 10.0f } }
    });

    gbphysics::DynamicBody sphere;
    sphere.entityId = 78;
    sphere.position = { 0.0f, 0.5f, 0.0f };
    sphere.halfExtents = { 0.5f, 0.5f, 0.5f };
    sphere.mass = 2.0f;
    sphere.sphere = true;
    sphere.useGravity = false;
    gbphysics::Aabb sphereCollider = gbphysics::DynamicBodyBounds(sphere);
    sphereCollider.entityId = sphere.entityId;
    sphereCollider.shape = gbphysics::ColliderShape::Sphere;
    sphereCollider.segmentStart = sphere.position;
    sphereCollider.segmentEnd = sphere.position;
    sphereCollider.radius = gbphysics::DynamicBodySphereRadius(sphere);
    sphereCollider.dynamicBody = true;
    sphereCollider.mass = sphere.mass;
    gbphysics::CollisionWorld dynamicWorld;
    dynamicWorld.Rebuild({ sphereCollider });

    gbphysics::PlayerController player;
    player.Reset({ -1.05f, gbphysics::PlayerController::HalfHeight(), 0.0f });
    player.grounded = true;
    gbphysics::Input push;
    push.moveX = 1.0f;
    player.Update(1.0f / 60.0f, push, staticWorld, std::nullopt, &dynamicWorld);
    Require(!player.BodyImpulses().empty(),
        "Player contact with a dynamic sphere produced no push impulse.");
    const gbphysics::BodyImpulse& impulse = player.BodyImpulses().front();
    Require(impulse.bodyEntityId == sphere.entityId &&
        impulse.impulse.x > 0.1f && impulse.contactNormal.x < -0.9f,
        "Player contact did not push the sphere away from the contact face.");

    gbphysics::DynamicBodyWorld simulation;
    Require(simulation.ApplyImpulseAtPoint(sphere, impulse.impulse, impulse.contactPoint) &&
        sphere.velocity.x > 0.0f,
        "The player contact impulse did not move the dynamic sphere.");
}

void TestDynamicBodyContacts() {
    gbphysics::CollisionWorld staticWorld;
    staticWorld.Rebuild({
        { { -20.0f, -1.0f, -20.0f }, { 20.0f, 0.0f, 20.0f } }
    });
    gbphysics::DynamicBodyWorld simulation;
    gbphysics::CollisionWorld dynamicWorld;

    gbphysics::DynamicBody movingBody;
    movingBody.entityId = 11;
    movingBody.position = { 0.0f, 0.5f, 0.0f };
    movingBody.velocity.x = 10.0f;
    movingBody.useGravity = false;
    gbphysics::DynamicBody impactedBody;
    impactedBody.entityId = 12;
    impactedBody.position = { 1.3f, 0.7f, 0.0f };
    std::vector<gbphysics::DynamicBody*> pair{ &movingBody, &impactedBody };
    Require(simulation.StepWorld(pair, 0.05f, staticWorld),
        "Dynamic-body collision rejected a valid step.");
    Require(movingBody.velocity.x < 10.0f && impactedBody.velocity.x > 0.0f &&
        std::abs(impactedBody.angularVelocity.z) > 0.01f,
        "A dynamic-body contact did not exchange linear and angular momentum.");

    movingBody.position = { 0.0f, 0.5f, 0.0f };
    movingBody.velocity = { 10.0f, 0.0f, 0.0f };
    impactedBody.position = { 1.3f, 0.7f, 0.0f };
    impactedBody.velocity = { 20.0f, 0.0f, 0.0f };
    movingBody.rotation = {};
    impactedBody.rotation = {};
    movingBody.angularVelocity = {};
    impactedBody.angularVelocity = {};
    impactedBody.useGravity = false;
    const bool movingAwayStep = simulation.StepWorld(pair, 0.05f, staticWorld);
    std::cout << "Dynamic-body separating pair: step " << movingAwayStep
        << ", x " << movingBody.position.x << ", vx " << movingBody.velocity.x
        << ".\n";
    Require(movingAwayStep && std::abs(movingBody.position.x - 0.5f) < 0.001f,
        "A body was incorrectly blocked by a dynamic collider moving away from it.");

    gbphysics::DynamicBody supportedBody;
    supportedBody.position = { 1.5f, 0.5f, 0.0f };
    gbphysics::PlayerController player;
    player.Reset({ 0.0f, 1.2f, 0.0f });
    gbphysics::Input moveRight;
    moveRight.moveX = 1.0f;
    for (int frame = 0; frame < 60; ++frame) {
        gbphysics::Aabb proxy{
            { supportedBody.position.x - 0.5f, 0.0f, -0.5f },
            { supportedBody.position.x + 0.5f, 1.0f, 0.5f }
        };
        proxy.entityId = 21;
        proxy.dynamicBody = true;
        proxy.mass = supportedBody.mass;
        proxy.velocity = supportedBody.velocity;
        dynamicWorld.Rebuild({ proxy });
        Require(simulation.Step(supportedBody, 1.0f / 60.0f, staticWorld),
            "Dynamic-body simulation rejected a player push step.");
        proxy.minimum.x = supportedBody.position.x - 0.5f;
        proxy.maximum.x = supportedBody.position.x + 0.5f;
        proxy.velocity = supportedBody.velocity;
        dynamicWorld.Rebuild({ proxy });
        player.Update(1.0f / 60.0f, moveRight, staticWorld, std::nullopt, &dynamicWorld);
        for (const gbphysics::BodyImpulse& impulse : player.BodyImpulses()) {
            Require(impulse.bodyEntityId == 21 &&
                simulation.ApplyImpulse(supportedBody, impulse.impulse) &&
                simulation.ApplyAngularImpulse(supportedBody, impulse.angularImpulse),
                "Player contact produced an invalid dynamic-body impulse.");
        }
    }
    Require(supportedBody.velocity.x > 0.1f &&
        std::isfinite(supportedBody.angularVelocity.z),
        "Player contact did not produce a stable push response.");

    gbphysics::Aabb platform{
        { -0.5f, 0.0f, -0.5f }, { 0.5f, 1.0f, 0.5f }
    };
    platform.entityId = 31;
    platform.dynamicBody = true;
    dynamicWorld.Rebuild({ platform });
    player.Reset({ 0.0f, 2.2f, 0.0f });
    player.Update(1.0f / 60.0f, {}, staticWorld, std::nullopt, &dynamicWorld);
    Require(player.grounded, "Player did not land on a dynamic body.");

    platform.minimum.x += 0.1f;
    platform.maximum.x += 0.1f;
    platform.frameDisplacement = { 0.1f, 0.0f, 0.0f };
    dynamicWorld.Rebuild({ platform });
    player.Update(1.0f / 60.0f, {}, staticWorld, std::nullopt, &dynamicWorld);
    Require(std::abs(player.position.x - 0.1f) < 0.01f,
        "Player was not carried by a moving dynamic body.");
    platform.minimum.x += 0.1f;
    platform.maximum.x += 0.1f;
    dynamicWorld.Rebuild({ platform });
    gbphysics::Input jump;
    jump.jump = true;
    player.Update(1.0f / 60.0f, jump, staticWorld, std::nullopt, &dynamicWorld);
    Require(std::abs(player.position.x - 0.2f) < 0.01f && player.velocity.x > 5.5f,
        "Jumping from a moving dynamic body did not inherit its velocity.");
    dynamicWorld.ClearFrameDisplacements();
    const gbphysics::Aabb* clearedPlatform = dynamicWorld.FindCollider(31);
    Require(clearedPlatform && clearedPlatform->frameDisplacement.x == 0.0f,
        "Collision-world rebuild did not register frame displacements for clearing.");
}

void TestFallAndLand() {
    gbphysics::CollisionWorld world;
    world.Rebuild({ { { -100.0f, -1.0f, -100.0f }, { 100.0f, 0.0f, 100.0f } } });
    gbphysics::PlayerController player;
    player.Reset({ 0.0f, 10.0f, 0.0f });
    for (int frame = 0; frame < 180; ++frame) player.Update(1.0f / 60.0f, {}, world);
    Require(player.grounded, "Falling player did not land.");
    Require(std::abs(player.position.y - (1.2f)) < 0.02f, "Player did not settle on the floor.");
    Require(player.velocity.y == 0.0f, "Landing did not clear vertical velocity.");
}

void TestMovingPlatformCarryAndJumpInheritance() {
    constexpr float frame = 1.0f / 60.0f;
    gbphysics::CollisionWorld world;
    gbphysics::Aabb platform{
        { -2.0f, -1.0f, -2.0f },
        { 2.0f, 0.0f, 2.0f }
    };
    platform.entityId = 42;
    world.Rebuild({ platform });
    gbphysics::PlayerController player;
    player.Reset({ 0.0f, 1.2f, 0.0f });
    for (int step = 0; step < 5; ++step) player.Update(frame, {}, world);
    Require(player.grounded, "Player did not settle on the moving platform.");

    platform.minimum.x += 0.1f;
    platform.maximum.x += 0.1f;
    world.Rebuild({ platform });
    Require(world.SetFrameDisplacement(42, { 0.1f, 0.0f, 0.0f }),
        "Moving platform displacement was not registered.");
    player.Update(frame, {}, world);
    Require(player.grounded && std::abs(player.position.x - 0.1f) < 0.01f,
        "Player was not carried by the horizontally moving platform.");

    world.ClearFrameDisplacements();
    player.Update(frame, {}, world);
    Require(std::abs(player.position.x - 0.1f) < 0.01f,
        "A platform's previous-frame displacement was applied more than once.");

    platform.minimum.z += 0.1f;
    platform.maximum.z += 0.1f;
    world.Rebuild({ platform });
    Require(world.SetFrameDisplacement(42, { 0.0f, 0.0f, 0.1f }),
        "Second moving platform displacement was not registered.");
    gbphysics::Input jump;
    jump.jump = true;
    player.Update(frame, jump, world);
    Require(player.velocity.y > 0.0f && player.velocity.z > 5.0f,
        "Jumping did not inherit the moving platform's velocity.");
    Require(std::abs(player.position.z - 0.1f) < 0.02f,
        "Jumping player did not move with the platform before takeoff.");
}

void TestDiscontinuousPlatformMovementDoesNotTeleportPlayer() {
    constexpr float frame = 1.0f / 60.0f;
    gbphysics::CollisionWorld world;
    gbphysics::Aabb platform{
        { -2.0f, -1.0f, -2.0f },
        { 2.0f, 0.0f, 2.0f }
    };
    platform.entityId = 45;
    world.Rebuild({ platform });

    gbphysics::PlayerController player;
    player.Reset({ 0.0f, 1.2f, 0.0f });
    for (int step = 0; step < 5; ++step) player.Update(frame, {}, world);
    Require(player.grounded, "Player did not settle on the platform before its discontinuous move.");

    platform.minimum.x += 10.0f;
    platform.maximum.x += 10.0f;
    world.Rebuild({ platform });
    Require(world.SetFrameDisplacement(45, { 10.0f, 0.0f, 0.0f }),
        "Discontinuous platform movement was not registered.");
    player.Update(frame, {}, world);

    Require(std::abs(player.position.x) < 0.1f && std::isfinite(player.position.y),
        "A discontinuous platform update teleported the player.");
}

void TestDynamicPlatformCarryRejectsDiscontinuousMovement() {
    constexpr float frame = 1.0f / 60.0f;
    const auto rejectsCorrection = [frame](gbphysics::Vec3 correction, bool jump) {
        gbphysics::Aabb platform{
            { -2.0f, -1.0f, -2.0f },
            { 2.0f, 0.0f, 2.0f }
        };
        platform.entityId = 46;
        platform.dynamicBody = true;
        gbphysics::CollisionWorld world;
        world.Rebuild({ platform });

        gbphysics::PlayerController player;
        player.Reset({ 0.0f, 1.2f, 0.0f });
        for (int step = 0; step < 5; ++step) player.Update(frame, {}, world);
        Require(player.grounded,
            "Player did not settle on the dynamic platform before it moved.");

        platform.minimum.x += correction.x;
        platform.maximum.x += correction.x;
        platform.minimum.y += correction.y;
        platform.maximum.y += correction.y;
        platform.minimum.z += correction.z;
        platform.maximum.z += correction.z;
        world.Rebuild({ platform });
        Require(world.SetFrameDisplacement(46, correction),
            "Dynamic platform displacement was not registered.");
        gbphysics::Input input;
        input.jump = jump;
        player.Update(frame, input, world);
        Require(std::abs(player.position.x) < 0.1f &&
            std::abs(player.position.z) < 0.1f &&
            std::isfinite(player.position.y),
            "A discontinuous dynamic-platform correction displaced the player.");
        if (jump) {
            Require(player.velocity.y > 0.0f &&
                std::abs(player.velocity.x) < 0.05f &&
                std::abs(player.velocity.z) < 0.05f,
                "A discontinuous platform correction was inherited as jump velocity.");
        }
    };
    rejectsCorrection({ 1.0f, 0.0f, 0.0f }, true);
    rejectsCorrection({ 0.0f, 0.0f, -1.5f }, false);
    rejectsCorrection({ 3.5f, 0.0f, 0.0f }, false);

    gbphysics::Aabb platform{
        { -2.0f, -1.0f, -2.0f },
        { 2.0f, 0.0f, 2.0f }
    };
    platform.entityId = 46;
    platform.dynamicBody = true;
    platform.velocity = { 6.0f, 0.0f, 0.0f };
    gbphysics::CollisionWorld world;
    world.Rebuild({ platform });
    gbphysics::PlayerController player;
    player.Reset({ 0.0f, 1.2f, 0.0f });
    for (int step = 0; step < 5; ++step) player.Update(frame, {}, world);
    Require(player.grounded,
        "Player did not settle before continuous dynamic-platform movement.");

    platform.minimum.x += 0.1f;
    platform.maximum.x += 0.1f;
    world.Rebuild({ platform });
    Require(world.SetFrameDisplacement(46, { 0.1f, 0.0f, 0.0f }),
        "Continuous dynamic platform displacement was not registered.");
    player.Update(frame, {}, world);
    Require(std::abs(player.position.x - 0.1f) < 0.02f,
        "Player was not carried by a continuously moving dynamic platform.");

    gbphysics::Aabb floor{
        { -100.0f, -1.0f, -100.0f },
        { 100.0f, 0.0f, 100.0f }
    };
    floor.entityId = 45;
    platform = {
        { -2.0f, 0.0f, -2.0f },
        { 2.0f, 0.1f, 2.0f }
    };
    platform.entityId = 46;
    platform.dynamicBody = true;
    platform.velocity = {};
    world.Rebuild({ floor, platform });
    player.Reset({ 0.0f, 1.3f, 0.0f });
    for (int step = 0; step < 5; ++step) player.Update(frame, {}, world);
    Require(player.grounded,
        "Player did not settle on the thin dynamic platform before repeated corrections.");
    for (int step = 0; step < 12; ++step) {
        platform.minimum.x += 0.5f;
        platform.maximum.x += 0.5f;
        world.Rebuild({ floor, platform });
        Require(world.SetFrameDisplacement(46, { 0.5f, 0.0f, 0.0f }),
            "Repeated dynamic-platform correction was not registered.");
        player.Update(frame, {}, world);
    }
    Require(std::abs(player.position.x) < 0.1f &&
        std::isfinite(player.position.y) &&
        player.position.y >= 1.19f && player.position.y < 1.35f,
        "Repeated platform corrections carried the player away or dropped them through the floor.");
}

void TestMovingPlatformCarryRespectsWalls() {
    gbphysics::CollisionWorld world;
    gbphysics::Aabb platform{
        { -2.0f, -1.0f, -2.0f },
        { 2.0f, 0.0f, 2.0f }
    };
    platform.entityId = 43;
    const gbphysics::Aabb wall{
        { 0.9f, 0.0f, -2.0f },
        { 1.2f, 5.0f, 2.0f }
    };
    world.Rebuild({ platform, wall });
    gbphysics::PlayerController player;
    player.Reset({ 0.0f, 1.2f, 0.0f });
    for (int step = 0; step < 5; ++step) player.Update(1.0f / 60.0f, {}, world);
    Require(player.grounded, "Player did not settle before the platform moved.");

    platform.minimum.x += 1.0f;
    platform.maximum.x += 1.0f;
    world.Rebuild({ platform, wall });
    Require(world.SetFrameDisplacement(43, { 1.0f, 0.0f, 0.0f }),
        "Wall-test platform displacement was not registered.");
    player.Update(1.0f / 60.0f, {}, world);
    Require(player.position.x < 0.5f,
        "Moving-platform carry tunneled the player through a static wall.");
}

void TestRotatingPlatformCarryAndJumpInheritance() {
    constexpr float frame = 1.0f / 60.0f;
    constexpr float pi = 3.14159265358979323846f;
    const auto makePlatform = [](float rotationY) {
        const float cosine = std::cos(rotationY);
        const float sine = std::sin(rotationY);
        const float halfX = 2.0f;
        const float halfY = 0.5f;
        const float halfZ = 1.0f;
        const float extentX = std::abs(cosine) * halfX + std::abs(sine) * halfZ;
        const float extentZ = std::abs(sine) * halfX + std::abs(cosine) * halfZ;
        gbphysics::Aabb platform{
            { -extentX, -halfY, -extentZ },
            { extentX, halfY, extentZ }
        };
        platform.entityId = 44;
        if (std::abs(rotationY) > 0.000001f) {
            platform.shape = gbphysics::ColliderShape::OrientedBox;
            platform.orientedCenter = {};
            platform.orientedAxes = {{
                { cosine, 0.0f, -sine },
                { 0.0f, 1.0f, 0.0f },
                { sine, 0.0f, cosine }
            }};
            platform.orientedHalfExtents = { halfX, halfY, halfZ };
        }
        return platform;
    };

    gbphysics::CollisionWorld world;
    world.Rebuild({ makePlatform(0.0f) });
    gbphysics::PlayerController player;
    player.Reset({ 1.5f, 1.2f, 0.0f });
    for (int step = 0; step < 5; ++step) player.Update(frame, {}, world);
    Require(player.grounded, "Player did not settle on the rotating platform.");

    world.Rebuild({ makePlatform(pi * 0.5f) });
    Require(world.SetFrameRotationY(44, {}, pi * 0.5f),
        "Rotating platform angular displacement was not registered.");
    player.Update(frame, {}, world);
    Require(player.grounded && std::abs(player.position.x) < 0.02f &&
        std::abs(player.position.z + 1.5f) < 0.02f,
        "Player was not carried along with the rotating platform.");
    world.ClearFrameDisplacements();
    player.Update(frame, {}, world);
    Require(std::abs(player.position.z + 1.5f) < 0.02f,
        "A platform's previous-frame rotation was applied more than once.");

    gbphysics::CollisionWorld blockedWorld;
    const gbphysics::Aabb wall{
        { -0.5f, 0.0f, -0.7f },
        { 0.5f, 3.0f, -0.5f }
    };
    blockedWorld.Rebuild({ makePlatform(0.0f), wall });
    gbphysics::PlayerController blockedPlayer;
    blockedPlayer.Reset({ 1.5f, 1.2f, 0.0f });
    for (int step = 0; step < 5; ++step) blockedPlayer.Update(frame, {}, blockedWorld);
    blockedWorld.Rebuild({ makePlatform(pi * 0.5f), wall });
    Require(blockedWorld.SetFrameRotationY(44, {}, pi * 0.5f),
        "Wall-test platform angular displacement was not registered.");
    blockedPlayer.Update(frame, {}, blockedWorld);
    Require(blockedPlayer.position.z > -0.1f,
        "Rotating-platform carry moved the player through a static wall.");

    gbphysics::CollisionWorld jumpWorld;
    jumpWorld.Rebuild({ makePlatform(0.0f) });
    gbphysics::PlayerController jumpingPlayer;
    jumpingPlayer.Reset({ 1.5f, 1.2f, 0.0f });
    for (int step = 0; step < 5; ++step) jumpingPlayer.Update(frame, {}, jumpWorld);
    constexpr float smallRotation = pi / 12.0f;
    jumpWorld.Rebuild({ makePlatform(smallRotation) });
    Require(jumpWorld.SetFrameRotationY(44, {}, smallRotation),
        "Jump-test platform angular displacement was not registered.");
    gbphysics::Input jump;
    jump.jump = true;
    jumpingPlayer.Update(frame, jump, jumpWorld);
    Require(jumpingPlayer.velocity.y > 0.0f && jumpingPlayer.velocity.z < -10.0f,
        "Jumping did not inherit the rotating platform's tangential velocity.");
}

void TestJumpAndCeiling() {
    gbphysics::CollisionWorld world;
    world.Rebuild({
        { { -20.0f, -1.0f, -20.0f }, { 20.0f, 0.0f, 20.0f } },
        { { -2.0f, 4.0f, -2.0f }, { 2.0f, 4.5f, 2.0f } }
    });
    gbphysics::PlayerController player;
    player.Reset({ 0.0f, 1.2f, 0.0f });
    for (int frame = 0; frame < 4; ++frame) player.Update(1.0f / 60.0f, {}, world);
    Require(player.grounded, "Player was not grounded before jumping.");
    gbphysics::Input jump;
    jump.jump = true;
    player.Update(1.0f / 60.0f, jump, world);
    Require(player.velocity.y > 0.0f, "Jump input did not launch the player.");
    for (int frame = 0; frame < 90; ++frame) player.Update(1.0f / 60.0f, {}, world);
    Require(player.grounded, "Player did not land after the jump.");
    Require(player.position.y < 3.0f, "Player passed through the low ceiling.");
}

void TestWallCollisionAndSprint() {
    gbphysics::CollisionWorld world;
    world.Rebuild({
        { { -20.0f, -1.0f, -20.0f }, { 20.0f, 0.0f, 20.0f } },
        { { 2.0f, 0.0f, -4.0f }, { 3.0f, 5.0f, 4.0f } }
    });
    gbphysics::PlayerController player;
    player.Reset({ 0.0f, 1.2f, 0.0f });
    for (int frame = 0; frame < 4; ++frame) player.Update(1.0f / 60.0f, {}, world);
    gbphysics::Input move;
    move.moveX = 1.0f;
    for (int frame = 0; frame < 120; ++frame) player.Update(1.0f / 60.0f, move, world);
    Require(player.position.x <= 1.55f, "Player passed through a solid wall.");
    Require(player.velocity.x == 0.0f, "Wall collision did not stop horizontal velocity.");

    player.Reset({ 0.0f, 1.2f, 8.0f });
    move.sprint = true;
    for (int frame = 0; frame < 30; ++frame) player.Update(1.0f / 60.0f, move, world);
    Require(player.velocity.x > 7.5f, "Sprint did not increase the walk speed.");
}

void TestWebMovementResponseAndIce() {
    gbphysics::CollisionWorld world;
    world.Rebuild({ { { -20.0f, -1.0f, -20.0f }, { 20.0f, 0.0f, 20.0f } } });
    gbphysics::PlayerController player;
    player.Reset({ 0.0f, 1.2f, 0.0f });
    for (int frame = 0; frame < 4; ++frame) player.Update(1.0f / 60.0f, {}, world);

    gbphysics::Input move;
    move.moveX = 1.0f;
    player.Update(1.0f / 60.0f, move, world);
    Require(std::abs(player.velocity.x - 7.5f) < 0.001f,
        "Ground movement should match the web engine's immediate 7.5 unit/s response.");

    player.Update(1.0f / 60.0f, {}, world);
    Require(player.velocity.x > 0.0f && player.velocity.x < 1.0f,
        "Ground movement did not use the web engine's short release deceleration.");

    player.Reset({ 0.0f, 1.2f, 0.0f });
    gbphysics::Input airMove;
    airMove.moveX = 1.0f;
    player.Update(1.0f / 60.0f, airMove, world);
    const float expectedAirSpeed = 7.5f * (1.0f - std::pow(0.0001f, (1.0f / 60.0f) / 0.07f));
    Require(std::abs(player.velocity.x - expectedAirSpeed) < 0.001f,
        "Air steering did not match the web engine's 70 ms response.");

    gbphysics::CollisionWorld iceWorld;
    iceWorld.Rebuild({
        { { -20.0f, -1.0f, -20.0f }, { 20.0f, 0.0f, 20.0f }, true }
    });
    player.Reset({ 0.0f, 1.2f, 0.0f });
    for (int frame = 0; frame < 4; ++frame) player.Update(1.0f / 60.0f, {}, iceWorld);
    player.Update(1.0f / 60.0f, move, iceWorld);
    Require(player.velocity.x > 0.0f && player.velocity.x < 7.5f,
        "Ice surface did not preserve the web engine's gradual acceleration and sliding feel.");
}

void TestWaterImmersionAndSwimJump() {
    gbphysics::CollisionWorld world;
    world.Rebuild({});

    gbphysics::PlayerController dry;
    gbphysics::PlayerController submerged;
    dry.Reset({ 0.0f, 2.0f, 0.0f });
    submerged.Reset({ 0.0f, 2.0f, 0.0f });
    dry.velocity = { 4.0f, -5.0f, 0.0f };
    submerged.velocity = dry.velocity;
    dry.Update(1.0f / 60.0f, {}, world);
    submerged.Update(1.0f / 60.0f, {}, world, 10.0f);

    Require(submerged.velocity.y > dry.velocity.y,
        "Water immersion did not reduce downward acceleration.");
    Require(std::abs(submerged.velocity.x) < std::abs(dry.velocity.x),
        "Water immersion did not damp horizontal movement.");
    Require(submerged.velocity.y >= -2.5f,
        "Water immersion exceeded the web engine's maximum fall speed.");

    gbphysics::Input swim;
    swim.jump = true;
    submerged.velocity.y = -4.0f;
    submerged.Update(1.0f / 60.0f, swim, world, 10.0f);
    Require(submerged.velocity.y >= 21.0f * 0.45f,
        "Holding jump while immersed did not apply the web engine's swim impulse.");

    gbphysics::PlayerController aboveWater;
    aboveWater.Reset({ 0.0f, 20.0f, 0.0f });
    aboveWater.velocity.y = -4.0f;
    aboveWater.Update(1.0f / 60.0f, swim, world, 10.0f);
    Require(aboveWater.velocity.y < 0.0f,
        "Water applied a swim impulse while the player was above its surface.");
}

void TestSpatialGridWithLargeFloor() {
    std::vector<gbphysics::Aabb> colliders;
    colliders.push_back({ { -10000.0f, -1.0f, -10000.0f }, { 10000.0f, 0.0f, 10000.0f } });
    for (int index = 0; index < 1000; ++index) {
        const float x = static_cast<float>(index * 20);
        colliders.push_back({ { x, 0.0f, 0.0f }, { x + 1.0f, 1.0f, 1.0f } });
    }
    gbphysics::CollisionWorld world;
    world.Rebuild(std::move(colliders));
    gbphysics::PlayerController player;
    player.Reset({ 0.0f, 15.0f, 0.0f });
    for (int frame = 0; frame < 120; ++frame) player.Update(1.0f / 60.0f, {}, world);
    Require(player.grounded, "Large colliders were not retained by the spatial grid.");
}

void TestLargeColliderQueriesFilterByBounds() {
    std::vector<gbphysics::Aabb> colliders;
    constexpr size_t colliderCount = 4096;
    colliders.reserve(colliderCount);
    for (size_t index = 0; index < colliderCount; ++index) {
        const float x = static_cast<float>(index) * 400.0f;
        colliders.push_back({
            { x, -100.0f, -100.0f },
            { x + 200.0f, 100.0f, 100.0f }
        });
    }

    gbphysics::CollisionWorld world;
    world.Rebuild(std::move(colliders));
    std::vector<const gbphysics::Aabb*> candidates;
    world.QueryColliders(
        { { 50.0f, 0.0f, 0.0f }, { 60.0f, 10.0f, 10.0f } },
        candidates);
    Require(candidates.size() == 1 && candidates.front() == &world.Colliders().front(),
        "A large-collider query returned distant broadphase candidates.");

    world.QueryColliders(
        { { 200.0f, 0.0f, 0.0f }, { 210.0f, 10.0f, 10.0f } },
        candidates);
    Require(candidates.size() == 1 && candidates.front() == &world.Colliders().front(),
        "A large-collider query dropped a candidate touching its query bounds.");

    const float lastColliderX = static_cast<float>(colliderCount - 1) * 400.0f;
    world.QueryColliders(
        { { lastColliderX + 50.0f, 0.0f, 0.0f },
          { lastColliderX + 60.0f, 10.0f, 10.0f } },
        candidates);
    Require(candidates.size() == 1 &&
        candidates.front() == &world.Colliders().back(),
        "A large-collider query missed an object in the far BVH branch.");

    world.QueryColliders(
        { { 250.0f, 0.0f, 0.0f }, { 350.0f, 10.0f, 10.0f } },
        candidates);
    Require(candidates.empty(),
        "A large-collider query returned an object from a non-overlapping gap.");
}

gbphysics::TerrainSurface MakeSlopedTerrain() {
    gbphysics::TerrainSurface terrain;
    terrain.resolution = 2;
    terrain.heights = { 0.0f, 1.0f, 0.0f, 1.0f };
    terrain.origin = { -10.0f, 0.0f, -10.0f };
    terrain.axisU = { 20.0f, 0.0f, 0.0f };
    terrain.axisV = { 0.0f, 0.0f, 20.0f };
    terrain.axisHeight = { 0.0f, 1.0f, 0.0f };
    terrain.worldVertices = {
        { -10.0f, 0.0f, -10.0f }, { 10.0f, 1.0f, -10.0f },
        { -10.0f, 0.0f, 10.0f }, { 10.0f, 1.0f, 10.0f }
    };
    return terrain;
}

void TestTerrainLandingAndSlopeWalking() {
    gbphysics::CollisionWorld world;
    world.Rebuild({}, { MakeSlopedTerrain() });
    Require(world.TerrainCount() == 1, "Terrain collision surface was not registered.");

    gbphysics::PlayerController player;
    player.Reset({ -4.0f, 8.0f, 0.0f });
    for (int frame = 0; frame < 180; ++frame) player.Update(1.0f / 60.0f, {}, world);
    Require(player.grounded, "Falling player did not land on the terrain heightfield.");
    Require(std::abs(player.position.y - 1.50f) < 0.06f,
        "Player did not land at the terrain surface height scaled by the part transform.");

    gbphysics::Input move;
    move.moveX = 1.0f;
    for (int frame = 0; frame < 60; ++frame) player.Update(1.0f / 60.0f, move, world);
    Require(player.grounded, "Player lost terrain contact while walking up a gradual slope.");
    Require(player.position.y > 1.7f, "Player did not follow the terrain slope.");
}

void TestPlayerStepsOntoPlatformsRestingOnTerrain() {
    const auto makeFlatTerrain = [] {
        gbphysics::TerrainSurface terrain;
        terrain.resolution = 2;
        terrain.heights = { 0.0f, 0.0f, 0.0f, 0.0f };
        terrain.origin = { -10.0f, 0.0f, -10.0f };
        terrain.axisU = { 20.0f, 0.0f, 0.0f };
        terrain.axisV = { 0.0f, 0.0f, 20.0f };
        terrain.axisHeight = { 0.0f, 1.0f, 0.0f };
        terrain.worldVertices = {
            { -10.0f, 0.0f, -10.0f }, { 10.0f, 0.0f, -10.0f },
            { -10.0f, 0.0f, 10.0f }, { 10.0f, 0.0f, 10.0f }
        };
        return terrain;
    };
    const std::array<gbphysics::Aabb, 2> platforms{
        gbphysics::Aabb{
            { -1.0f, 0.0f, -1.0f }, { 1.0f, 0.1f, 1.0f }
        },
        gbphysics::Aabb{
            { -1.0f, 0.0f, -2.0f }, { 1.0f, 0.5f, 2.0f }
        }
    };

    for (size_t index = 0; index < platforms.size(); ++index) {
        gbphysics::Aabb platform = platforms[index];
        platform.entityId = index + 1;
        gbphysics::CollisionWorld world;
        world.Rebuild({ platform }, { makeFlatTerrain() });
        gbphysics::PlayerController player;
        player.Reset({ -2.0f, gbphysics::PlayerController::HalfHeight(), 0.0f });
        for (int frame = 0; frame < 5; ++frame) {
            player.Update(1.0f / 60.0f, {}, world);
        }
        Require(player.grounded,
            "Player did not settle on terrain before approaching its platform.");

        gbphysics::Input move;
        move.moveX = 1.0f;
        for (int frame = 0; frame < 12; ++frame) {
            player.Update(1.0f / 60.0f, move, world);
        }
        for (int frame = 0; frame < 4; ++frame) {
            player.Update(1.0f / 60.0f, {}, world);
        }

        Require(player.grounded && player.position.x > -1.25f &&
            std::abs(player.position.y -
                (platform.maximum.y + gbphysics::PlayerController::HalfHeight())) < 0.06f,
            "Player was pushed away instead of standing on a platform resting on terrain.");
    }

    gbphysics::Aabb stretchedPlatform{
        { -1.0f, 0.0f, -5.0f },
        { 8.0f, 0.1f, 5.0f }
    };
    stretchedPlatform.entityId = 3;
    gbphysics::CollisionWorld stretchedWorld;
    stretchedWorld.Rebuild({ stretchedPlatform }, { makeFlatTerrain() });
    gbphysics::PlayerController stretchedPlayer;
    stretchedPlayer.Reset({ -2.0f, gbphysics::PlayerController::HalfHeight(), 0.0f });
    for (int frame = 0; frame < 5; ++frame) {
        stretchedPlayer.Update(1.0f / 60.0f, {}, stretchedWorld);
    }
    gbphysics::Input walkAcross;
    walkAcross.moveX = 1.0f;
    for (int frame = 0; frame < 60; ++frame) {
        stretchedPlayer.Update(1.0f / 60.0f, walkAcross, stretchedWorld);
    }
    for (int frame = 0; frame < 6; ++frame) {
        stretchedPlayer.Update(1.0f / 60.0f, {}, stretchedWorld);
    }
    Require(stretchedPlayer.grounded && stretchedPlayer.position.x > 4.0f &&
        stretchedPlayer.position.x < 7.0f &&
        std::abs(stretchedPlayer.position.y -
            (stretchedPlatform.maximum.y + gbphysics::PlayerController::HalfHeight())) < 0.06f,
        "Player could not walk across a stretched, thin platform resting on Terrain.");
}

void TestPlayerTraversesSpawnLocationOnTerrain() {
    gbphysics::TerrainSurface terrain;
    terrain.resolution = 65;
    terrain.origin = { -48.0f, 0.0f, -150.0f };
    terrain.axisU = { 96.0f, 0.0f, 0.0f };
    terrain.axisV = { 0.0f, 0.0f, 300.0f };
    terrain.axisHeight = { 0.0f, 1.0f, 0.0f };
    terrain.heights.assign(terrain.resolution * terrain.resolution, 0.0f);
    for (uint32_t z = 0; z < terrain.resolution; ++z) {
        for (uint32_t x = 0; x < terrain.resolution; ++x) {
            terrain.worldVertices.push_back({
                -48.0f + static_cast<float>(x) * 1.5f,
                0.0f,
                -150.0f + static_cast<float>(z) * 4.6875f
            });
        }
    }

    gbphysics::Aabb spawnLocation{
        { 21.0f, -0.15f, -10.0f },
        { 29.0f, 0.15f, -2.0f }
    };
    spawnLocation.entityId = 7;
    gbphysics::CollisionWorld world;
    world.Rebuild({ spawnLocation }, { terrain });

    constexpr float frame = 1.0f / 60.0f;
    gbphysics::PlayerController player;
    player.Reset({ 16.0f, gbphysics::PlayerController::HalfHeight(), -6.0f });
    for (int step = 0; step < 5; ++step) player.Update(frame, {}, world);
    Require(player.grounded,
        "Player did not settle on Terrain before approaching the SpawnLocation.");

    gbphysics::Input input;
    input.moveX = 1.0f;
    bool jumped = false;
    float previousX = player.position.x;
    float previousY = player.position.y;
    for (int step = 0; step < 180; ++step) {
        input.jump = step == 0;
        player.Update(frame, input, world);
        if (step == 0) {
            jumped = player.position.y >
                gbphysics::PlayerController::HalfHeight() + 0.1f;
        }
        const float frameDisplacement = std::sqrt(
            std::pow(player.position.x - previousX, 2.0f) +
            std::pow(player.position.y - previousY, 2.0f));
        Require(std::isfinite(frameDisplacement) && frameDisplacement < 0.4f,
            "Walking and jumping across the SpawnLocation caused a player teleport.");
        previousX = player.position.x;
        previousY = player.position.y;
    }

    Require(jumped && player.grounded && player.position.x > 29.0f &&
        player.position.x < 45.0f &&
        std::abs(player.position.y - gbphysics::PlayerController::HalfHeight()) < 0.06f,
        "Player did not land safely on Terrain after crossing the SpawnLocation.");
}

void TestTerrainMountainTraversalAndSteepFaceBlocking() {
    const auto makeRamp = [](float grade) {
        gbphysics::TerrainSurface terrain;
        terrain.resolution = 33;
        terrain.origin = { -8.0f, 0.0f, -8.0f };
        terrain.axisU = { 16.0f, 0.0f, 0.0f };
        terrain.axisV = { 0.0f, 0.0f, 16.0f };
        terrain.axisHeight = { 0.0f, 1.0f, 0.0f };
        terrain.heights.reserve(terrain.resolution * terrain.resolution);
        terrain.worldVertices.reserve(terrain.resolution * terrain.resolution);
        for (uint32_t z = 0; z < terrain.resolution; ++z) {
            for (uint32_t x = 0; x < terrain.resolution; ++x) {
                const float worldX = -8.0f + static_cast<float>(x) * 0.5f;
                const float height = std::max(0.0f, (worldX + 4.0f) * grade);
                terrain.heights.push_back(height);
                terrain.worldVertices.push_back({
                    worldX,
                    height,
                    -8.0f + static_cast<float>(z) * 0.5f
                });
            }
        }
        return terrain;
    };

    gbphysics::CollisionWorld walkableWorld;
    walkableWorld.Rebuild({}, { makeRamp(1.0f) });
    gbphysics::PlayerController climber;
    climber.Reset({ -6.0f, 1.2f, 0.0f });
    for (int frame = 0; frame < 5; ++frame) {
        climber.Update(1.0f / 60.0f, {}, walkableWorld);
    }
    gbphysics::Input move;
    move.moveX = 1.0f;
    for (int frame = 0; frame < 60; ++frame) {
        climber.Update(1.0f / 60.0f, move, walkableWorld);
        float surfaceHeight = 0.0f;
        Require(walkableWorld.SampleTerrainHeight(
            climber.position.x, climber.position.z, surfaceHeight),
            "The player left the walkable mountain heightfield unexpectedly.");
        if (!climber.grounded ||
            std::abs(climber.position.y -
                (surfaceHeight + gbphysics::PlayerController::HalfHeight())) >= 0.08f) {
            std::cerr << "Mountain frame " << frame << " position=("
                << climber.position.x << ", " << climber.position.y << ", "
                << climber.position.z << ") surface=" << surfaceHeight
                << " grounded=" << climber.grounded << '\n';
            Require(false, "The player lost contact or floated above a walkable mountain slope.");
        }
    }
    Require(climber.position.y > 5.0f,
        "The player did not climb the continuous mountain slope.");

    gbphysics::CollisionWorld steepWalkableWorld;
    steepWalkableWorld.Rebuild({}, { makeRamp(3.2f) });
    gbphysics::PlayerController steepClimber;
    steepClimber.Reset({ -6.0f, 1.2f, 0.0f });
    for (int frame = 0; frame < 5; ++frame) {
        steepClimber.Update(1.0f / 60.0f, {}, steepWalkableWorld);
    }
    for (int frame = 0; frame < 60; ++frame) {
        steepClimber.Update(1.0f / 60.0f, move, steepWalkableWorld);
        float surfaceHeight = 0.0f;
        Require(steepWalkableWorld.SampleTerrainHeight(
            steepClimber.position.x, steepClimber.position.z, surfaceHeight) &&
            steepClimber.grounded &&
            std::abs(steepClimber.position.y -
                (surfaceHeight + gbphysics::PlayerController::HalfHeight())) < 0.08f,
            "The player could not follow a steep but walkable Terrain slope.");
    }
    Require(steepClimber.position.y > 10.0f,
        "The player did not climb the 3.2:1 Terrain slope.");

    gbphysics::CollisionWorld cliffWorld;
    cliffWorld.Rebuild({}, { makeRamp(4.0f) });
    gbphysics::PlayerController blocked;
    blocked.Reset({ -5.0f, 1.2f, 0.0f });
    for (int frame = 0; frame < 5; ++frame) {
        blocked.Update(1.0f / 60.0f, {}, cliffWorld);
    }
    for (int frame = 0; frame < 120; ++frame) {
        blocked.Update(1.0f / 60.0f, move, cliffWorld);
    }
    Require(blocked.grounded && blocked.position.x < -3.8f &&
        blocked.position.y < 1.6f,
        "A steep terrain face let the player pass through and rise above empty space.");
}

void TestTerrainNarrowRidgeCannotBeSkipped() {
    gbphysics::TerrainSurface terrain;
    terrain.resolution = 257;
    terrain.origin = { -8.0f, 0.0f, -8.0f };
    terrain.axisU = { 16.0f, 0.0f, 0.0f };
    terrain.axisV = { 0.0f, 0.0f, 16.0f };
    terrain.axisHeight = { 0.0f, 1.0f, 0.0f };
    terrain.heights.reserve(terrain.resolution * terrain.resolution);
    terrain.worldVertices.reserve(terrain.resolution * terrain.resolution);
    for (uint32_t z = 0; z < terrain.resolution; ++z) {
        for (uint32_t x = 0; x < terrain.resolution; ++x) {
            const float worldX = -8.0f + static_cast<float>(x) * 0.0625f;
            const float worldZ = -8.0f + static_cast<float>(z) * 0.0625f;
            const float height = x == 128 ? 4.0f : 0.0f;
            terrain.heights.push_back(height);
            terrain.worldVertices.push_back({ worldX, height, worldZ });
        }
    }

    gbphysics::CollisionWorld world;
    world.Rebuild({}, { terrain });
    gbphysics::PlayerController player;
    player.Reset({ -0.0625f, gbphysics::PlayerController::HalfHeight(), 0.0f });
    for (int frame = 0; frame < 5; ++frame) {
        player.Update(1.0f / 60.0f, {}, world);
    }
    gbphysics::Input move;
    move.moveX = 1.0f;
    player.Update(1.0f / 60.0f, move, world);

    Require(player.grounded && player.position.x < 0.0f,
        "A single horizontal movement step skipped a narrow high-resolution Terrain ridge.");
}

void TestTerrainCollisionMatchesRenderedTriangles() {
    gbphysics::TerrainSurface terrain;
    terrain.resolution = 2;
    terrain.heights = { 0.0f, 0.0f, 0.0f, 1.0f };
    terrain.origin = { -100.0f, 0.0f, -100.0f };
    terrain.axisU = { 200.0f, 0.0f, 0.0f };
    terrain.axisV = { 0.0f, 0.0f, 200.0f };
    terrain.axisHeight = { 0.0f, 1.0f, 0.0f };
    terrain.worldVertices = {
        { -100.0f, 0.0f, -100.0f }, { 100.0f, 0.0f, -100.0f },
        { -100.0f, 0.0f, 100.0f }, { 100.0f, 1.0f, 100.0f }
    };

    gbphysics::CollisionWorld world;
    world.Rebuild({}, { terrain });
    gbphysics::PlayerController player;
    player.Reset({ 0.0f, 4.0f, 0.0f });
    for (int frame = 0; frame < 180; ++frame) player.Update(1.0f / 60.0f, {}, world);

    Require(player.grounded, "Player did not land on the terrain saddle.");
    Require(player.position.y < 1.23f,
        "Terrain collision used bilinear height instead of the rendered triangle surface.");
    Require(player.position.y > 1.16f,
        "Terrain triangle collision applied an incorrect height scale.");
}

void TestTransformedTerrainCollisionMatchesRenderedTriangles() {
    gbphysics::TerrainSurface terrain;
    terrain.resolution = 65;
    terrain.origin = { -40.0f, -5.0f, -30.0f };
    terrain.axisU = { 80.0f, 2.0f, 0.0f };
    terrain.axisV = { 0.0f, 1.0f, 80.0f };
    terrain.axisHeight = { 2.0f, 12.0f, -1.0f };
    terrain.heights.reserve(terrain.resolution * terrain.resolution);
    terrain.worldVertices.reserve(terrain.resolution * terrain.resolution);
    for (uint32_t z = 0; z < terrain.resolution; ++z) {
        for (uint32_t x = 0; x < terrain.resolution; ++x) {
            const float u = static_cast<float>(x) /
                static_cast<float>(terrain.resolution - 1);
            const float v = static_cast<float>(z) /
                static_cast<float>(terrain.resolution - 1);
            const float height = 0.45f +
                0.22f * std::sin(static_cast<float>(x) * 0.37f) *
                    std::cos(static_cast<float>(z) * 0.29f);
            terrain.heights.push_back(height);
            terrain.worldVertices.push_back({
                terrain.origin.x + terrain.axisU.x * u +
                    terrain.axisV.x * v + terrain.axisHeight.x * height,
                terrain.origin.y + terrain.axisU.y * u +
                    terrain.axisV.y * v + terrain.axisHeight.y * height,
                terrain.origin.z + terrain.axisU.z * u +
                    terrain.axisV.z * v + terrain.axisHeight.z * height
            });
        }
    }

    gbphysics::CollisionWorld world;
    world.Rebuild({}, { terrain });
    for (uint32_t z = 0; z + 1 < terrain.resolution; ++z) {
        for (uint32_t x = 0; x + 1 < terrain.resolution; ++x) {
            const size_t topLeft = static_cast<size_t>(z) * terrain.resolution + x;
            const std::array<std::array<float, 2>, 4> fractions{ {
                { 0.2f, 0.3f },
                { 0.8f, 0.7f },
                { 0.0f, 0.0f },
                { 1.0f, 1.0f }
            } };
            for (const auto& fraction : fractions) {
                const float fx = fraction[0];
                const float fz = fraction[1];
                const std::array<const gbphysics::Vec3*, 4> corners{ {
                    &terrain.worldVertices[topLeft],
                    &terrain.worldVertices[topLeft + 1],
                    &terrain.worldVertices[topLeft + terrain.resolution],
                    &terrain.worldVertices[topLeft + terrain.resolution + 1]
                } };
                const std::array<float, 4> weights = fx + fz <= 1.0f
                    ? std::array<float, 4>{ 1.0f - fx - fz, fx, fz, 0.0f }
                    : std::array<float, 4>{ 0.0f, 1.0f - fz, 1.0f - fx, fx + fz - 1.0f };
                gbphysics::Vec3 renderedPoint{};
                for (size_t corner = 0; corner < corners.size(); ++corner) {
                    renderedPoint.x += corners[corner]->x * weights[corner];
                    renderedPoint.y += corners[corner]->y * weights[corner];
                    renderedPoint.z += corners[corner]->z * weights[corner];
                }

                float collisionHeight = 0.0f;
                const bool sampled = world.SampleTerrainHeight(
                    renderedPoint.x, renderedPoint.z, collisionHeight);
                if (!sampled) {
                    std::cerr << "Transformed Terrain sample failed at cell=("
                        << x << ", " << z << ") fraction=(" << fx << ", " << fz
                        << ") world=(" << renderedPoint.x << ", " << renderedPoint.z
                        << ") expectedHeight=" << renderedPoint.y << '\n';
                }
                Require(sampled,
                    "Transformed Terrain sampling failed inside a rendered triangle.");
                if (std::abs(collisionHeight - renderedPoint.y) >= 0.002f) {
                    std::cerr << "Transformed Terrain mismatch at cell=(" << x << ", "
                        << z << ") fraction=(" << fx << ", " << fz << ") expected="
                        << renderedPoint.y << " actual=" << collisionHeight << '\n';
                }
                Require(std::abs(collisionHeight - renderedPoint.y) < 0.002f,
                    "Transformed Terrain collision diverged from a rendered triangle.");
            }
        }
    }
}

void TestTerrainSpawnSelection() {
    gbphysics::TerrainSurface terrain;
    terrain.resolution = 7;
    terrain.axisU = { 4.0f, 0.0f, 0.0f };
    terrain.axisV = { 0.0f, 0.0f, 4.0f };
    terrain.worldVertices.reserve(49);
    for (uint32_t z = 0; z < terrain.resolution; ++z) {
        for (uint32_t x = 0; x < terrain.resolution; ++x) {
            const float height = x == 0 || x + 1 == terrain.resolution ? 0.0f : 1.0f;
            terrain.worldVertices.push_back({
                -2.0f + static_cast<float>(x) * (4.0f / 6.0f),
                height,
                -2.0f + static_cast<float>(z) * (4.0f / 6.0f)
            });
        }
    }

    const auto spawn = gbphysics::FindTerrainSpawn(terrain, 0.45f);
    Require(spawn.has_value(), "Terrain spawn selection rejected a walkable interior.");
    Require(std::abs(spawn->x) < 0.001f && std::abs(spawn->y - 1.0f) < 0.001f,
        "Terrain spawn selection did not choose the flattest central location.");

    terrain.resolution = 2;
    terrain.worldVertices = {
        { -1.0f, 0.0f, -1.0f }, { 1.0f, 0.0f, -1.0f },
        { -1.0f, 0.0f, 1.0f }, { 1.0f, 2.0f, 1.0f }
    };
    const auto center = gbphysics::TerrainCenter(terrain);
    Require(center.has_value() && std::abs(center->y) < 0.001f,
        "Even-resolution terrain center did not follow the rendered triangle diagonal.");
    Require(!gbphysics::FindTerrainSpawn(terrain, 0.45f).has_value(),
        "Terrain spawn selection accepted a grid without a safe interior.");
}

void TestTerrainSeamNormalAveraging() {
    gbterrain::SeamNormals seamNormals;
    seamNormals.Add({ 10.0f, 3.0f, -2.0f }, { 0.0f, 1.0f, 0.0f });
    seamNormals.Add({ 10.00001f, 3.0f, -2.0f },
        { 0.0f, 0.70710678f, 0.70710678f });
    const auto normal = seamNormals.FindNormalized({ 10.0f, 3.0f, -2.0f });
    Require(normal.has_value(), "Coincident terrain edges did not share accumulated normals.");
    Require(std::abs(normal->y - 0.9238795f) < 0.001f &&
        std::abs(normal->z - 0.3826834f) < 0.001f,
        "Terrain seam normal was not normalized after averaging both tiles.");
    Require(!seamNormals.FindNormalized({ 10.01f, 3.0f, -2.0f }).has_value(),
        "Terrain seam matching merged distinct edge positions.");
}

void TestCameraObstructionDistance() {
    const gbphysics::Aabb wall{
        { -1.0f, -1.0f, 5.0f }, { 1.0f, 1.0f, 6.0f }
    };
    const auto hit = gbphysics::CameraObstructionDistance(
        { 0.0f, 0.0f, 0.0f }, { 0.0f, 0.0f, 2.0f }, wall, 10.0f, 0.25f);
    Require(hit.has_value() && std::abs(*hit - 4.75f) < 0.001f,
        "Camera collision did not apply sphere clearance or normalize its direction.");
    Require(!gbphysics::CameraObstructionDistance(
        { 2.0f, 0.0f, 0.0f }, { 0.0f, 0.0f, 1.0f }, wall, 10.0f, 0.25f),
        "Camera collision reported an obstruction for a parallel miss.");
    const auto inside = gbphysics::CameraObstructionDistance(
        { 0.0f, 0.0f, 5.0f }, { 0.0f, 0.0f, 1.0f }, wall, 10.0f, 0.25f);
    Require(inside.has_value() && *inside == 0.0f,
        "Camera collision did not safely report an origin inside an obstacle.");
    Require(!gbphysics::CameraObstructionDistance(
        { 0.0f, 0.0f, 0.0f }, { 0.0f, 0.0f, 1.0f }, wall, 4.0f, 0.25f),
        "Camera collision returned an obstruction beyond the requested range.");
    const float obstructedThirdPersonDistance =
        gbphysics::CameraDistanceAfterObstruction(10.0f, 0.2f);
    Require(std::abs(obstructedThirdPersonDistance -
            gbphysics::kMinimumThirdPersonCameraDistance) < 0.001f &&
        !gbphysics::IsFirstPersonCameraRequested(obstructedThirdPersonDistance),
        "A camera obstruction forced third-person mode into first person.");
    Require(!gbphysics::IsFirstPersonCameraRequested(10.0f) &&
        gbphysics::IsFirstPersonCameraRequested(0.2f),
        "First-person mode did not follow the user's zoom target.");
    Require(gbphysics::CameraObstructionAllowed(wall),
        "Static world geometry stopped participating in camera collision.");
    gbphysics::Aabb importedModel = wall;
    importedModel.cameraIgnore = true;
    Require(!gbphysics::CameraObstructionAllowed(importedModel),
        "An imported model was allowed to trap the third-person camera.");
    gbphysics::Aabb physicalObject = wall;
    physicalObject.dynamicBody = true;
    Require(!gbphysics::CameraObstructionAllowed(physicalObject),
        "A movable physical object was allowed to trap the third-person camera.");
    gbphysics::Aabb dynamicMesh = wall;
    dynamicMesh.dynamicBodiesOnly = true;
    Require(!gbphysics::CameraObstructionAllowed(dynamicMesh),
        "A dynamic-only imported mesh was allowed to trap the third-person camera.");
}

void TestRobustInputsAndTriggerBounds() {
    gbphysics::CollisionWorld world;
    gbphysics::PlayerController player;
    player.Reset({ 1.0f, 2.0f, 3.0f });
    player.velocity = { 4.0f, 5.0f, 6.0f };
    gbphysics::Input invalid;
    invalid.moveX = std::numeric_limits<float>::quiet_NaN();
    player.Update(1.0f / 60.0f, invalid, world);
    Require(player.position.x == 1.0f && player.position.y == 2.0f &&
        player.position.z == 3.0f && player.velocity.y == 5.0f,
        "Non-finite movement input corrupted the player state.");

    const gbphysics::Aabb playerBounds{
        { -0.5f, 0.0f, -0.5f }, { 0.5f, 2.0f, 0.5f }
    };
    const gbphysics::Aabb triggerBounds{
        { 0.4f, 1.0f, 0.4f }, { 1.4f, 3.0f, 1.4f }
    };
    Require(gbphysics::AabbIntersects(playerBounds, triggerBounds),
        "Trigger intersection missed a corner overlap.");
    const gbphysics::Aabb touchingBounds{
        { 0.5f, 0.0f, -0.5f }, { 1.5f, 2.0f, 0.5f }
    };
    Require(!gbphysics::AabbIntersects(playerBounds, touchingBounds),
        "Touching AABBs were incorrectly treated as overlapping.");
}

void TestFrameIndependentAnimationBlend() {
    const auto applyForOneSecond = [](int framesPerSecond) {
        float value = 0.0f;
        const float delta = 1.0f / static_cast<float>(framesPerSecond);
        for (int frame = 0; frame < framesPerSecond; ++frame) {
            value += (1.0f - value) * gbanimation::FrameIndependentBlend(delta, 0.2f);
        }
        return value;
    };
    const float at30 = applyForOneSecond(30);
    const float at60 = applyForOneSecond(60);
    const float at144 = applyForOneSecond(144);
    Require(std::abs(at30 - at60) < 1e-5f && std::abs(at60 - at144) < 1e-5f,
        "Avatar pose blending changed with the render frame rate.");
    Require(gbanimation::FrameIndependentBlend(0.0f, 0.2f) == 0.0f &&
        gbanimation::FrameIndependentBlend(0.1f, 1.0f) == 1.0f,
        "Avatar pose blending did not handle zero delta or a full blend.");
}

void TestCameraFramingFitsWorldBounds() {
    const gbphysics::Aabb bounds{
        { -15.0f, -1.0f, -15.0f }, { 15.0f, 4.0f, 15.0f }
    };
    constexpr float aspect = 16.0f / 10.0f;
    constexpr float verticalFov = 1.134464f;
    constexpr float pitch = -0.24f;
    const auto distance = gbcamera::FitDistanceToBounds(
        bounds, aspect, verticalFov, pitch);
    Require(distance.has_value(), "Camera framing rejected finite world bounds.");

    const float centerY = (bounds.minimum.y + bounds.maximum.y) * 0.5f;
    const float centerZ = (bounds.minimum.z + bounds.maximum.z) * 0.5f;
    const float forwardY = std::sin(pitch);
    const float forwardZ = std::cos(pitch);
    const float upY = std::cos(pitch);
    const float upZ = -std::sin(pitch);
    const float tanVertical = std::tan(verticalFov * 0.5f);
    const float tanHorizontal = tanVertical * aspect;
    for (float x : { bounds.minimum.x, bounds.maximum.x }) {
        for (float y : { bounds.minimum.y, bounds.maximum.y }) {
            for (float z : { bounds.minimum.z, bounds.maximum.z }) {
                const float relativeY = y - centerY;
                const float relativeZ = z - centerZ;
                const float depth = *distance +
                    relativeY * forwardY + relativeZ * forwardZ;
                Require(depth > 0.1f, "Camera framing placed a world corner behind the camera.");
                Require(std::abs(x) <= depth * tanHorizontal + 0.01f,
                    "Camera framing clipped a world corner horizontally.");
                Require(std::abs(relativeY * upY + relativeZ * upZ) <=
                    depth * tanVertical + 0.01f,
                    "Camera framing clipped a world corner vertically.");
            }
        }
    }
    const auto portraitDistance = gbcamera::FitDistanceToBounds(
        bounds, 0.75f, verticalFov, pitch);
    Require(portraitDistance.has_value() && *portraitDistance > *distance,
        "Camera framing did not account for a narrower viewport.");
}

void TestTiltedTerrainHeightSampling() {
    gbphysics::TerrainSurface terrain;
    terrain.resolution = 2;
    terrain.heights = { 0.0f, 1.0f, 0.0f, 1.0f };
    terrain.origin = { -10.0f, 0.0f, -10.0f };
    terrain.axisU = { 10.0f, 0.0f, 0.0f };
    terrain.axisV = { 0.0f, 0.0f, 10.0f };
    terrain.axisHeight = { 4.0f, 1.0f, 2.0f };
    terrain.worldVertices = {
        { -10.0f, 0.0f, -10.0f }, { 4.0f, 1.0f, -8.0f },
        { -10.0f, 0.0f, 0.0f }, { 4.0f, 1.0f, 2.0f }
    };

    gbphysics::CollisionWorld world;
    world.Rebuild({}, { terrain });
    gbphysics::PlayerController player;
    player.Reset({ -3.0f, 5.0f, -4.0f });
    for (int frame = 0; frame < 180; ++frame) player.Update(1.0f / 60.0f, {}, world);

    Require(player.grounded, "Player did not land on the horizontally tilted terrain surface.");
    Require(std::abs(player.position.y - 1.70f) < 0.08f,
        "Tilted terrain height sampling did not invert the transformed heightfield.");
}

void TestWedgeSlopeWalking() {
    gbphysics::CollisionWorld world;
    world.Rebuild({
        { { -5.0f, 0.0f, -5.0f }, { 5.0f, 5.0f, 5.0f }, false, true }
    });

    gbphysics::PlayerController player;
    player.Reset({ -4.0f, 1.7f, 0.0f });
    for (int frame = 0; frame < 5; ++frame) player.Update(1.0f / 60.0f, {}, world);
    Require(player.grounded, "Player did not settle on the low end of the wedge.");

    gbphysics::Input move;
    move.moveX = 1.0f;
    for (int frame = 0; frame < 60; ++frame) player.Update(1.0f / 60.0f, move, world);
    Require(player.grounded, "Player lost contact while climbing the wedge slope.");
    Require(player.position.y > 3.5f, "Player did not follow the wedge's rising surface.");
}

void TestWedgeUndersideBlocksJump() {
    gbphysics::CollisionWorld world;
    world.Rebuild({
        { { -5.0f, -0.5f, -5.0f }, { 5.0f, 0.5f, 5.0f } },
        { { -5.0f, 3.0f, -5.0f }, { 5.0f, 8.0f, 5.0f }, false, true }
    });

    gbphysics::PlayerController player;
    player.Reset({ 0.0f, 1.7f, 0.0f });
    for (int frame = 0; frame < 5; ++frame) player.Update(1.0f / 60.0f, {}, world);
    Require(player.grounded, "Player did not settle on the floor beneath the wedge.");

    gbphysics::Input jump;
    jump.jump = true;
    float peakHeight = player.position.y;
    for (int frame = 0; frame < 60; ++frame) {
        player.Update(1.0f / 60.0f, frame == 0 ? jump : gbphysics::Input{}, world);
        peakHeight = std::max(peakHeight, player.position.y);
    }

    Require(std::isfinite(player.position.y) && peakHeight < 2.0f,
        "Player jumped through the wedge underside or was displaced onto its top.");
    Require(player.grounded, "Player did not return to the floor after hitting the wedge underside.");
}

void TestDepenetrationAndStepUp() {
    gbphysics::CollisionWorld embeddedWorld;
    embeddedWorld.Rebuild({
        { { -1.0f, -1.0f, -1.0f }, { 1.0f, 1.0f, 1.0f } }
    });
    gbphysics::PlayerController player;
    player.Reset({ 0.0f, 0.0f, 0.0f });
    player.Update(1.0f / 60.0f, {}, embeddedWorld);
    Require(std::abs(player.position.x) > 1.4f || std::abs(player.position.z) > 1.4f ||
        player.position.y > 2.1f, "Player remained trapped inside a solid collider.");
    gbphysics::Input move;
    move.moveZ = 1.0f;
    for (int frame = 0; frame < 30; ++frame) player.Update(1.0f / 60.0f, move, embeddedWorld);
    Require(player.position.z > 0.5f || std::abs(player.position.x) > 1.4f,
        "Player could not move after depenetration.");

    gbphysics::CollisionWorld stairs;
    stairs.Rebuild({
        { { -10.0f, -1.0f, -10.0f }, { 10.0f, 0.0f, 10.0f } },
        { { 1.0f, 0.0f, -3.0f }, { 5.0f, 0.75f, 3.0f } }
    });
    player.Reset({ 0.0f, 1.2f, 0.0f });
    for (int frame = 0; frame < 4; ++frame) player.Update(1.0f / 60.0f, {}, stairs);
    gbphysics::Input forward;
    forward.moveX = 1.0f;
    for (int frame = 0; frame < 25; ++frame) player.Update(1.0f / 60.0f, forward, stairs);
    Require(player.position.x > 1.5f, "Grounded player could not step onto a low platform.");
    Require(std::abs(player.position.y - 1.95f) < 0.03f,
        "Step-up did not place the player at the platform's surface height.");
}

void TestSphereAndCapsuleCollisionShapes() {
    gbphysics::Aabb sphere{
        { -0.5f, -0.5f, -0.5f },
        { 0.5f, 0.5f, 0.5f }
    };
    sphere.shape = gbphysics::ColliderShape::Sphere;
    sphere.segmentStart = {};
    sphere.segmentEnd = {};
    sphere.radius = 0.5f;

    gbphysics::Aabb capsule{
        { -0.5f, -0.5f, -0.5f },
        { 0.5f, 0.5f, 0.5f }
    };
    capsule.shape = gbphysics::ColliderShape::Capsule;
    capsule.segmentStart = { 0.0f, -0.25f, 0.0f };
    capsule.segmentEnd = { 0.0f, 0.25f, 0.0f };
    capsule.radius = 0.5f;
    capsule.endRadius = capsule.radius;

    gbphysics::Aabb cylinder = capsule;
    cylinder.shape = gbphysics::ColliderShape::Cylinder;
    cylinder.segmentStart = { 0.0f, -0.5f, 0.0f };
    cylinder.segmentEnd = { 0.0f, 0.5f, 0.0f };

    gbphysics::Aabb cone = cylinder;
    cone.shape = gbphysics::ColliderShape::Cone;
    cone.endRadius = 0.0f;

    for (const gbphysics::Aabb& collider : std::array{ sphere, capsule, cylinder, cone }) {
        gbphysics::CollisionWorld world;
        world.Rebuild({ collider });
        gbphysics::PlayerController player;
        player.Reset({ 0.8f, 0.0f, 0.8f });
        player.Update(1.0f / 60.0f, {}, world);
        Require(std::abs(player.position.x - 0.8f) < 0.001f &&
            std::abs(player.position.z - 0.8f) < 0.001f,
            "Rounded collider incorrectly blocked the player's bounding-box corner.");

        const float overlapX = collider.shape == gbphysics::ColliderShape::Cone ? 0.3f : 0.7f;
        player.Reset({ overlapX, 0.0f, 0.0f });
        player.Update(1.0f / 60.0f, {}, world);
        Require(player.position.x > overlapX + 0.2f,
            "Player embedded in a rounded or tapered primitive instead of being separated.");
    }
}

void TestTriangleMeshDoesNotCollideThroughItsBounds() {
    auto mesh = std::make_shared<gbphysics::StaticTriangleMesh>();
    mesh->vertices = {
        { -2.0f, 0.0f, -2.0f }, { -2.0f, 5.0f, -2.0f },
        { -2.0f, 5.0f, 2.0f }, { -2.0f, 0.0f, 2.0f },
        { 2.0f, 0.0f, -2.0f }, { 2.0f, 5.0f, -2.0f },
        { 2.0f, 5.0f, 2.0f }, { 2.0f, 0.0f, 2.0f }
    };
    const std::array<uint32_t, 12> sideIndices{
        0, 1, 2, 0, 2, 3,
        4, 6, 5, 4, 7, 6
    };
    for (int copy = 0; copy < 10; ++copy) {
        mesh->indices.insert(
            mesh->indices.end(), sideIndices.begin(), sideIndices.end());
    }
    gbphysics::Aabb meshCollider{
        { -2.0f, 0.0f, -2.0f },
        { 2.0f, 5.0f, 2.0f }
    };
    meshCollider.shape = gbphysics::ColliderShape::TriangleMesh;
    meshCollider.triangleMesh = mesh;
    meshCollider.dynamicBodiesOnly = true;

    gbphysics::Aabb playerProxy{
        { -2.0f, 0.0f, -2.0f },
        { 2.0f, 5.0f, 2.0f }
    };
    playerProxy.playerOnly = true;
    gbphysics::CollisionWorld dynamicCollisionWorld;
    dynamicCollisionWorld.Rebuild({ meshCollider, playerProxy });
    gbphysics::DynamicBody body;
    body.position = { 0.0f, 3.0f, 0.0f };
    body.halfExtents = { 0.4f, 0.4f, 0.4f };
    gbphysics::DynamicBodyWorld dynamicWorld;
    for (int step = 0; step < 60; ++step) {
        Require(dynamicWorld.Step(body, 1.0f / 60.0f, dynamicCollisionWorld),
            "Dynamic-body step failed with a static triangle mesh.");
    }
    Require(body.position.y < 0.0f,
        "Dynamic body collided with the mesh AABB or player-only proxy.");

    gbphysics::CollisionWorld playerCollisionWorld;
    playerCollisionWorld.Rebuild({ meshCollider });
    gbphysics::PlayerController player;
    player.Reset({ 0.0f, 3.0f, 0.0f });
    for (int step = 0; step < 60; ++step) {
        player.Update(1.0f / 60.0f, {}, playerCollisionWorld);
    }
    Require(player.position.y < 0.0f,
        "Player controller treated a dynamic-only triangle mesh as a solid AABB.");
}

} // namespace

int main() {
    try {
        gbphysics::CollisionWorld world;
        gbphysics::PlayerController player;
        player.Reset({});
        player.grounded = true;
        gbphysics::Input forward;
        forward.moveZ = 1.0f;
        player.Update(1.0f / 60.0f, forward, world);
        Require(player.velocity.z > 0.0f, "Forward input did not move toward positive Z.");
        Require(std::abs(player.velocity.x) < 0.001f, "Forward input added unintended sideways movement.");

        player.Reset({});
        player.grounded = true;
        gbphysics::Input right;
        right.moveX = -1.0f;
        player.Update(1.0f / 60.0f, right, world);
        Require(player.velocity.x < 0.0f, "Screen-right input did not match the web renderer's X direction.");
        Require(std::abs(player.velocity.z) < 0.001f, "Screen-right input added unintended forward movement.");

        player.Reset({});
        player.grounded = true;
        gbphysics::Input rotatedForward;
        rotatedForward.moveZ = 1.0f;
        rotatedForward.cameraYaw = 1.57079632679f;
        player.Update(1.0f / 60.0f, rotatedForward, world);
        Require(player.velocity.x > 0.0f, "Forward input did not rotate with the camera.");
        Require(std::abs(player.velocity.z) < 0.001f, "Rotated forward input retained an unintended Z component.");

    player.Reset({});
    gbphysics::Input firstPerson;
    firstPerson.firstPerson = true;
    firstPerson.cameraYaw = 1.57079632679f;
    player.Update(1.0f / 60.0f, firstPerson, world);
    Require(std::abs(player.facing - 0.2f) < 0.001f,
        "First-person character rotation did not follow the web camera turn rate.");

        TestFallAndLand();
        TestFixedStepAccumulator();
        TestMovingPlatformCarryAndJumpInheritance();
        TestDiscontinuousPlatformMovementDoesNotTeleportPlayer();
        TestDynamicPlatformCarryRejectsDiscontinuousMovement();
        TestMovingPlatformCarryRespectsWalls();
        TestRotatingPlatformCarryAndJumpInheritance();
        TestDynamicBodyRotationMatchesRenderer();
        TestOrientedBoxCollisionPrecision();
        TestDynamicBodyPhysics();
        TestDynamicBodyGravityAndGroundFriction();
        TestDynamicSphereUsesRoundContacts();
        TestDynamicBodyStackStability();
        TestDynamicBodyCollisionConservation();
        TestDynamicBodyRestitutionAndFrameRate();
        TestDynamicBodyOrientedAndHighSpeedContacts();
        TestFastDynamicBodiesDoNotCross();
        TestFastDynamicSphereDoesNotTunnelThroughStaticSphere();
        TestPlayerPushesDynamicSphere();
        TestDynamicBodyContacts();
        TestJumpAndCeiling();
        TestWallCollisionAndSprint();
        TestWebMovementResponseAndIce();
        TestWaterImmersionAndSwimJump();
        TestSpatialGridWithLargeFloor();
        TestLargeColliderQueriesFilterByBounds();
        TestTerrainLandingAndSlopeWalking();
        TestPlayerStepsOntoPlatformsRestingOnTerrain();
        TestPlayerTraversesSpawnLocationOnTerrain();
        TestTerrainMountainTraversalAndSteepFaceBlocking();
        TestTerrainNarrowRidgeCannotBeSkipped();
        TestTerrainCollisionMatchesRenderedTriangles();
        TestTransformedTerrainCollisionMatchesRenderedTriangles();
        TestTerrainSpawnSelection();
        TestTerrainSeamNormalAveraging();
        TestCameraObstructionDistance();
        TestRobustInputsAndTriggerBounds();
        TestFrameIndependentAnimationBlend();
        TestCameraFramingFitsWorldBounds();
        TestTiltedTerrainHeightSampling();
        TestWedgeSlopeWalking();
        TestWedgeUndersideBlocksJump();
        TestDepenetrationAndStepUp();
        TestSphereAndCapsuleCollisionShapes();
        TestTriangleMeshDoesNotCollideThroughItsBounds();
        std::cout << "Native player physics tests passed.\n";
        return 0;
    } catch (const std::exception& error) {
        std::cerr << "Native player physics test failed: " << error.what() << '\n';
        return 1;
    }
}
