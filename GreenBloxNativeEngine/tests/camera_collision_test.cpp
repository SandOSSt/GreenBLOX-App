#include "../camera_collision.h"

#include <cassert>

int main() {
    gbphysics::CollisionWorld world;
    const gbphysics::Aabb wall{
        { -1.0f, -1.0f, 4.0f },
        { 1.0f, 1.0f, 5.0f }
    };
    world.Rebuild({ wall });

    assert(gbphysics::LineOfSightBlocked(
        world, nullptr, { 0.0f, 0.0f, 0.0f }, { 0.0f, 0.0f, 10.0f }));
    assert(!gbphysics::LineOfSightBlocked(
        world, nullptr, { 3.0f, 0.0f, 0.0f }, { 3.0f, 0.0f, 10.0f }));
    assert(!gbphysics::LineOfSightBlocked(
        world, nullptr, { 0.0f, 0.0f, 0.0f }, { 0.0f, 0.0f, 4.05f }));

    gbphysics::Aabb importedWall = wall;
    importedWall.cameraIgnore = true;
    world.Rebuild({ importedWall });
    assert(gbphysics::LineOfSightBlocked(
        world, nullptr, { 0.0f, 0.0f, 0.0f }, { 0.0f, 0.0f, 10.0f }));

    gbphysics::Aabb rotatedWall{
        { -0.5f, -2.5f, 4.0f },
        { 2.5f, 0.5f, 6.0f }
    };
    rotatedWall.shape = gbphysics::ColliderShape::OrientedBox;
    rotatedWall.orientedCenter = { 1.0f, -1.0f, 5.0f };
    const float diagonal = std::sqrt(0.5f);
    rotatedWall.orientedAxes = {
        gbphysics::Vec3{ diagonal, diagonal, 0.0f },
        gbphysics::Vec3{ -diagonal, diagonal, 0.0f },
        gbphysics::Vec3{ 0.0f, 0.0f, 1.0f }
    };
    rotatedWall.orientedHalfExtents = { 2.0f, 0.1f, 1.0f };
    world.Rebuild({ rotatedWall });
    assert(!gbphysics::LineOfSightBlocked(
        world, nullptr, { 0.0f, 0.0f, 0.0f }, { 0.0f, 0.0f, 10.0f }));

    gbphysics::Aabb playerProxy = wall;
    playerProxy.playerOnly = true;
    world.Rebuild({ playerProxy });
    assert(!gbphysics::LineOfSightBlocked(
        world, nullptr, { 0.0f, 0.0f, 0.0f }, { 0.0f, 0.0f, 10.0f }));

    gbphysics::CollisionWorld dynamicWorld;
    dynamicWorld.Rebuild({ wall });
    world.Rebuild({});
    assert(gbphysics::LineOfSightBlocked(
        world, &dynamicWorld, { 0.0f, 0.0f, 0.0f }, { 0.0f, 0.0f, 10.0f }));
}
