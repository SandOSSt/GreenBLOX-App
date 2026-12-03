#pragma once

#include "game_physics.h"
#include "rbxphys.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <limits>
#include <unordered_map>
#include <unordered_set>
#include <vector>

namespace gbphysics {

struct DynamicBody {
    uint64_t entityId = 0;
    Vec3 position{};
    Vec3 velocity{};
    Vec3 rotation{};
    Vec3 angularVelocity{};
    Vec3 halfExtents{ 0.5f, 0.5f, 0.5f };
    float mass = 1.0f;
    float restitution = 0.0f;
    float friction = 0.6f;
    bool useGravity = true;
    bool wedge = false;
    bool sphere = false;
    bool grounded = false;
};

struct DynamicContact {
    Vec3 point{};
    Vec3 normal{};
    float separation = 0.0f;
};

struct DynamicBodyRotationBasis {
    Vec3 xAxis{};
    Vec3 yAxis{};
    Vec3 zAxis{};
};

inline DynamicBodyRotationBasis GetDynamicBodyRotationBasis(Vec3 rotation) {
    const float cx = std::cos(rotation.x);
    const float sx = std::sin(rotation.x);
    const float cy = std::cos(rotation.y);
    const float sy = std::sin(rotation.y);
    const float cz = std::cos(rotation.z);
    const float sz = std::sin(rotation.z);
    return {
        { cz * cy + sz * sx * sy, sz * cx, sz * sx * cy - cz * sy },
        { cz * sx * sy - sz * cy, cz * cx, sz * sy + cz * sx * cy },
        { cx * sy, -sx, cx * cy }
    };
}

inline float DynamicBodySphereRadius(const DynamicBody& body) {
    return std::max({ body.halfExtents.x, body.halfExtents.y, body.halfExtents.z });
}

inline float DynamicBodyVolume(const DynamicBody& body) {
    if (body.sphere) {
        constexpr float fourThirdsPi = 4.1887902047863909846f;
        const float radius = DynamicBodySphereRadius(body);
        return fourThirdsPi * radius * radius * radius;
    }
    return 8.0f * body.halfExtents.x * body.halfExtents.y * body.halfExtents.z *
        (body.wedge ? 0.5f : 1.0f);
}

inline Vec3 DynamicBodyWorldHalfExtents(const DynamicBody& body) {
    if (body.sphere) {
        const float radius = DynamicBodySphereRadius(body);
        return { radius, radius, radius };
    }
    const DynamicBodyRotationBasis basis = GetDynamicBodyRotationBasis(body.rotation);
    return {
        std::abs(basis.xAxis.x) * body.halfExtents.x +
            std::abs(basis.yAxis.x) * body.halfExtents.y +
            std::abs(basis.zAxis.x) * body.halfExtents.z,
        std::abs(basis.xAxis.y) * body.halfExtents.x +
            std::abs(basis.yAxis.y) * body.halfExtents.y +
            std::abs(basis.zAxis.y) * body.halfExtents.z,
        std::abs(basis.xAxis.z) * body.halfExtents.x +
            std::abs(basis.yAxis.z) * body.halfExtents.y +
            std::abs(basis.zAxis.z) * body.halfExtents.z
    };
}

inline Aabb DynamicBodyBounds(const DynamicBody& body) {
    const Vec3 extent = DynamicBodyWorldHalfExtents(body);
    return {
        { body.position.x - extent.x, body.position.y - extent.y, body.position.z - extent.z },
        { body.position.x + extent.x, body.position.y + extent.y, body.position.z + extent.z }
    };
}

class DynamicBodyWorld {
public:
    DynamicBodyWorld() = default;
    ~DynamicBodyWorld() { rp_world_destroy(backend_); }
    DynamicBodyWorld(const DynamicBodyWorld&) = delete;
    DynamicBodyWorld& operator=(const DynamicBodyWorld&) = delete;

    bool ApplyImpulse(DynamicBody& body, Vec3 impulse) const {
        if (!ValidBody(body) || !Finite(impulse)) return false;
        const Vec3 nextVelocity = Add(body.velocity, Scale(impulse, 1.0f / body.mass));
        if (!Finite(nextVelocity)) return false;
        body.velocity = nextVelocity;
        return true;
    }

    bool ApplyAngularImpulse(DynamicBody& body, Vec3 impulse) const {
        if (!ValidBody(body) || !Finite(impulse)) return false;
        const Vec3 nextVelocity = Add(
            body.angularVelocity, InverseInertiaWorld(body, impulse));
        if (!Finite(nextVelocity)) return false;
        body.angularVelocity = nextVelocity;
        return true;
    }

    bool ApplyImpulseAtPoint(DynamicBody& body, Vec3 impulse, Vec3 point) const {
        if (!Finite(point)) return false;
        const Vec3 offset = Subtract(point, CenterOfMassPosition(body));
        const Vec3 angularImpulse = Cross(offset, impulse);
        DynamicBody updated = body;
        if (!ApplyImpulse(updated, impulse) ||
            !ApplyAngularImpulse(updated, angularImpulse)) return false;
        body = updated;
        return true;
    }

    bool Step(DynamicBody& body, float delta, const CollisionWorld& world) {
        std::vector<DynamicBody*> bodies{ &body };
        return StepWorld(bodies, delta, world);
    }

    bool StepWorld(
        const std::vector<DynamicBody*>& bodies,
        float delta,
        const CollisionWorld& world) {
        if (!std::isfinite(delta) || delta < 0.0f) return false;
        if (delta == 0.0f) return true;
        for (size_t index = 0; index < bodies.size(); ++index) {
            if (!bodies[index] || !ValidBody(*bodies[index])) return false;
            for (size_t other = index + 1; other < bodies.size(); ++other) {
                if (bodies[index] == bodies[other]) return false;
            }
        }
        if (bodies.empty()) return true;
        delta = std::min(delta, 0.05f);
        ResolveStaticSweeps(bodies, delta, world);
        return StepBackend(bodies, delta, world);
    }

    std::vector<DynamicContact> GetDebugContacts() const {
        std::vector<DynamicContact> contacts;
        const int contactCount = rp_world_contact_count(backend_);
        contacts.reserve(static_cast<size_t>(std::max(contactCount, 0)));
        for (int index = 0; index < contactCount; ++index) {
            rp_contact_info contact{};
            if (!rp_world_get_contact(backend_, index, &contact)) continue;
            const bool dynamicA = rp_body_get_user(backend_, contact.body_a) != nullptr;
            const bool dynamicB = rp_body_get_user(backend_, contact.body_b) != nullptr;
            if (!dynamicA && !dynamicB) continue;
            const Vec3 normal = FromRp(contact.normal);
            contacts.push_back({
                FromRp(contact.point),
                dynamicA ? Scale(normal, -1.0f) : normal,
                contact.separation
            });
        }
        return contacts;
    }

private:
    static constexpr float kGravity = 76.0f;
    static constexpr float kContactTolerance = 0.01f;
    static constexpr float kPenetrationSlop = 0.002f;
    static constexpr float kToiTimeEpsilon = 0.0001f;
    static constexpr int kMaximumToiEvents = 16;
    static constexpr int kVelocityIterations = 8;
    static constexpr int kPositionIterations = 5;

    struct Quaternion {
        float x = 0.0f;
        float y = 0.0f;
        float z = 0.0f;
        float w = 1.0f;
    };

    struct OrientedBox {
        Vec3 center{};
        std::array<Vec3, 3> axes{};
        Vec3 halfExtents{};
    };

    struct Contact {
        DynamicBody* bodyA = nullptr;
        DynamicBody* bodyB = nullptr;
        Vec3 normal{};
        Vec3 point{};
        float penetration = 0.0f;
        float penetrationSlop = kPenetrationSlop;
        float friction = 0.6f;
        float restitution = 0.0f;
        float restitutionTarget = 0.0f;
        float normalImpulse = 0.0f;
        Vec3 tangentImpulse{};
    };

    static bool Finite(Vec3 value) {
        return std::isfinite(value.x) && std::isfinite(value.y) &&
            std::isfinite(value.z);
    }

    static bool ValidBody(const DynamicBody& body) {
        return Finite(body.position) && Finite(body.velocity) &&
            Finite(body.rotation) && Finite(body.angularVelocity) &&
            Finite(body.halfExtents) && body.halfExtents.x > 0.0f &&
            body.halfExtents.y > 0.0f && body.halfExtents.z > 0.0f &&
            std::isfinite(body.mass) && body.mass > 0.0f &&
            std::isfinite(body.restitution) && std::isfinite(body.friction);
    }

    static Vec3 Add(Vec3 left, Vec3 right) {
        return { left.x + right.x, left.y + right.y, left.z + right.z };
    }

    static Vec3 Subtract(Vec3 left, Vec3 right) {
        return { left.x - right.x, left.y - right.y, left.z - right.z };
    }

    static Vec3 Scale(Vec3 value, float scale) {
        return { value.x * scale, value.y * scale, value.z * scale };
    }

    static float Dot(Vec3 left, Vec3 right) {
        return left.x * right.x + left.y * right.y + left.z * right.z;
    }

    static Vec3 Cross(Vec3 left, Vec3 right) {
        return {
            left.y * right.z - left.z * right.y,
            left.z * right.x - left.x * right.z,
            left.x * right.y - left.y * right.x
        };
    }

    static float Length(Vec3 value) {
        return std::sqrt(std::max(0.0f, Dot(value, value)));
    }

    static Vec3 Normalize(Vec3 value) {
        const float length = Length(value);
        return length > 1e-7f ? Scale(value, 1.0f / length) : Vec3{};
    }

    static Quaternion Multiply(Quaternion left, Quaternion right) {
        return {
            left.w * right.x + left.x * right.w + left.y * right.z - left.z * right.y,
            left.w * right.y - left.x * right.z + left.y * right.w + left.z * right.x,
            left.w * right.z + left.x * right.y - left.y * right.x + left.z * right.w,
            left.w * right.w - left.x * right.x - left.y * right.y - left.z * right.z
        };
    }

    static Quaternion ToQuaternion(Vec3 rotation) {
        const float halfX = rotation.x * 0.5f;
        const float halfY = rotation.y * 0.5f;
        const float halfZ = rotation.z * 0.5f;
        const Quaternion aroundX{ std::sin(halfX), 0.0f, 0.0f, std::cos(halfX) };
        const Quaternion aroundY{ 0.0f, std::sin(halfY), 0.0f, std::cos(halfY) };
        const Quaternion aroundZ{ 0.0f, 0.0f, std::sin(halfZ), std::cos(halfZ) };
        return Multiply(Multiply(aroundZ, aroundY), aroundX);
    }

    static void Normalize(Quaternion& rotation) {
        const double length = std::sqrt(
            static_cast<double>(rotation.x) * rotation.x +
            static_cast<double>(rotation.y) * rotation.y +
            static_cast<double>(rotation.z) * rotation.z +
            static_cast<double>(rotation.w) * rotation.w);
        if (!std::isfinite(length) || length <= 1e-12) {
            rotation = {};
            return;
        }
        const float inverseLength = static_cast<float>(1.0 / length);
        rotation.x *= inverseLength;
        rotation.y *= inverseLength;
        rotation.z *= inverseLength;
        rotation.w *= inverseLength;
    }

    static Vec3 ToEuler(Quaternion rotation) {
        return {
            std::atan2(
                2.0f * (rotation.w * rotation.x + rotation.y * rotation.z),
                1.0f - 2.0f * (rotation.x * rotation.x + rotation.y * rotation.y)),
            std::asin(std::clamp(
                2.0f * (rotation.w * rotation.y - rotation.z * rotation.x), -1.0f, 1.0f)),
            std::atan2(
                2.0f * (rotation.w * rotation.z + rotation.x * rotation.y),
                1.0f - 2.0f * (rotation.y * rotation.y + rotation.z * rotation.z))
        };
    }

    static void IntegrateRotation(DynamicBody& body, float delta) {
        const double speed = std::sqrt(
            static_cast<double>(body.angularVelocity.x) * body.angularVelocity.x +
            static_cast<double>(body.angularVelocity.y) * body.angularVelocity.y +
            static_cast<double>(body.angularVelocity.z) * body.angularVelocity.z);
        if (!std::isfinite(speed) || speed <= 1e-8) return;
        const double halfAngle = speed * delta * 0.5;
        const float scale = static_cast<float>(std::sin(halfAngle) / speed);
        const Quaternion worldDelta{
            body.angularVelocity.x * scale,
            body.angularVelocity.y * scale,
            body.angularVelocity.z * scale,
            static_cast<float>(std::cos(halfAngle))
        };
        Quaternion orientation = Multiply(worldDelta, ToQuaternion(body.rotation));
        Normalize(orientation);
        body.rotation = ToEuler(orientation);
    }

    static Vec3 ToLocal(Vec3 rotation, Vec3 vector) {
        const DynamicBodyRotationBasis basis = GetDynamicBodyRotationBasis(rotation);
        return {
            Dot(basis.xAxis, vector),
            Dot(basis.yAxis, vector),
            Dot(basis.zAxis, vector)
        };
    }

    static Vec3 ToWorld(Vec3 rotation, Vec3 vector) {
        const DynamicBodyRotationBasis basis = GetDynamicBodyRotationBasis(rotation);
        return Add(
            Add(Scale(basis.xAxis, vector.x), Scale(basis.yAxis, vector.y)),
            Scale(basis.zAxis, vector.z));
    }

    static Vec3 CenterOfMassPosition(const DynamicBody& body) {
        if (!body.wedge) return body.position;
        const DynamicBodyRotationBasis basis = GetDynamicBodyRotationBasis(body.rotation);
        return Add(body.position, Add(
            Scale(basis.xAxis, body.halfExtents.x / 3.0f),
            Scale(basis.yAxis, -body.halfExtents.y / 3.0f)));
    }

    static Vec3 InverseInertiaWorld(const DynamicBody& body, Vec3 angularImpulse) {
        if (body.sphere) {
            const float radius = DynamicBodySphereRadius(body);
            const float inverseInertia =
                1.0f / std::max(0.4f * body.mass * radius * radius, 1e-6f);
            return Scale(angularImpulse, inverseInertia);
        }
        const Vec3 localImpulse = ToLocal(body.rotation, angularImpulse);
        const float inertiaX = body.wedge
            ? body.mass * (2.0f * body.halfExtents.y * body.halfExtents.y / 9.0f +
                body.halfExtents.z * body.halfExtents.z / 3.0f)
            : body.mass * (body.halfExtents.y * body.halfExtents.y +
                body.halfExtents.z * body.halfExtents.z) / 3.0f;
        const float inertiaY = body.wedge
            ? body.mass * (2.0f * body.halfExtents.x * body.halfExtents.x / 9.0f +
                body.halfExtents.z * body.halfExtents.z / 3.0f)
            : body.mass * (body.halfExtents.x * body.halfExtents.x +
                body.halfExtents.z * body.halfExtents.z) / 3.0f;
        const float inertiaZ = body.wedge
            ? body.mass * 2.0f *
                (body.halfExtents.x * body.halfExtents.x +
                    body.halfExtents.y * body.halfExtents.y) / 9.0f
            : body.mass * (body.halfExtents.x * body.halfExtents.x +
                body.halfExtents.y * body.halfExtents.y) / 3.0f;
        const Vec3 localVelocityChange{
            localImpulse.x / std::max(inertiaX, 1e-6f),
            localImpulse.y / std::max(inertiaY, 1e-6f),
            localImpulse.z / std::max(inertiaZ, 1e-6f)
        };
        return ToWorld(body.rotation, localVelocityChange);
    }

    static void ApplyImpulseAtPointInternal(
        DynamicBody& body,
        Vec3 impulse,
        Vec3 point) {
        body.velocity = Add(body.velocity, Scale(impulse, 1.0f / body.mass));
        body.angularVelocity = Add(
            body.angularVelocity, InverseInertiaWorld(
                body, Cross(Subtract(point, CenterOfMassPosition(body)), impulse)));
    }

    static OrientedBox MakeBox(const DynamicBody& body) {
        const DynamicBodyRotationBasis basis = GetDynamicBodyRotationBasis(body.rotation);
        return { body.position, { basis.xAxis, basis.yAxis, basis.zAxis }, body.halfExtents };
    }

    static OrientedBox MakeBox(const Aabb& collider) {
        const Vec3 center = Scale(Add(collider.minimum, collider.maximum), 0.5f);
        if (collider.shape == ColliderShape::OrientedBox) {
            const auto unitAxis = [](Vec3 axis, Vec3 fallback) {
                const Vec3 normalized = Normalize(axis);
                return Length(normalized) > 0.5f ? normalized : fallback;
            };
            const Vec3 halfExtents = collider.orientedHalfExtents;
            if (Finite(collider.orientedCenter) && Finite(halfExtents) &&
                halfExtents.x > 0.0f && halfExtents.y > 0.0f && halfExtents.z > 0.0f) {
                return {
                    collider.orientedCenter,
                    {
                        unitAxis(collider.orientedAxes[0], { 1.0f, 0.0f, 0.0f }),
                        unitAxis(collider.orientedAxes[1], { 0.0f, 1.0f, 0.0f }),
                        unitAxis(collider.orientedAxes[2], { 0.0f, 0.0f, 1.0f })
                    },
                    halfExtents
                };
            }
        }
        return {
            center,
            { Vec3{ 1.0f, 0.0f, 0.0f }, Vec3{ 0.0f, 1.0f, 0.0f },
              Vec3{ 0.0f, 0.0f, 1.0f } },
            Scale(Subtract(collider.maximum, collider.minimum), 0.5f)
        };
    }

    static Vec3 BoxWorldHalfExtents(const OrientedBox& box) {
        return {
            std::abs(box.axes[0].x) * box.halfExtents.x +
                std::abs(box.axes[1].x) * box.halfExtents.y +
                std::abs(box.axes[2].x) * box.halfExtents.z,
            std::abs(box.axes[0].y) * box.halfExtents.x +
                std::abs(box.axes[1].y) * box.halfExtents.y +
                std::abs(box.axes[2].y) * box.halfExtents.z,
            std::abs(box.axes[0].z) * box.halfExtents.x +
                std::abs(box.axes[1].z) * box.halfExtents.y +
                std::abs(box.axes[2].z) * box.halfExtents.z
        };
    }

    static Aabb BoxBounds(const OrientedBox& box) {
        const Vec3 extent = BoxWorldHalfExtents(box);
        return { Subtract(box.center, extent), Add(box.center, extent) };
    }

    static float ProjectionRadius(const OrientedBox& box, Vec3 axis) {
        return box.halfExtents.x * std::abs(Dot(box.axes[0], axis)) +
            box.halfExtents.y * std::abs(Dot(box.axes[1], axis)) +
            box.halfExtents.z * std::abs(Dot(box.axes[2], axis));
    }

    static Vec3 SupportFaceCenter(const OrientedBox& box, Vec3 direction) {
        Vec3 point = box.center;
        for (size_t index = 0; index < box.axes.size(); ++index) {
            const float projection = Dot(box.axes[index], direction);
            const float extent = index == 0 ? box.halfExtents.x :
                (index == 1 ? box.halfExtents.y : box.halfExtents.z);
            if (std::abs(projection) > 1e-5f) {
                point = Add(point, Scale(box.axes[index], std::copysign(extent, projection)));
            }
        }
        return point;
    }

    static bool TestAxis(
        const OrientedBox& boxA,
        const OrientedBox& boxB,
        Vec3 centerDelta,
        Vec3 candidateAxis,
        float& minimumPenetration,
        Vec3& normal) {
        const float axisLength = Length(candidateAxis);
        if (axisLength < 1e-5f) return true;
        const Vec3 axis = Scale(candidateAxis, 1.0f / axisLength);
        const float distance = Dot(centerDelta, axis);
        const float penetration = ProjectionRadius(boxA, axis) +
            ProjectionRadius(boxB, axis) - std::abs(distance);
        if (penetration < -kContactTolerance) return false;
        if (penetration < minimumPenetration) {
            minimumPenetration = std::max(0.0f, penetration);
            normal = distance < 0.0f ? Scale(axis, -1.0f) : axis;
        }
        return true;
    }

    static bool FindContact(
        const OrientedBox& boxA,
        const OrientedBox& boxB,
        Vec3& normal,
        float& penetration,
        Vec3& point) {
        const Vec3 centerDelta = Subtract(boxB.center, boxA.center);
        penetration = std::numeric_limits<float>::max();
        normal = {};
        for (size_t index = 0; index < 3; ++index) {
            if (!TestAxis(boxA, boxB, centerDelta, boxA.axes[index], penetration, normal) ||
                !TestAxis(boxA, boxB, centerDelta, boxB.axes[index], penetration, normal)) {
                return false;
            }
        }
        for (const Vec3 axisA : boxA.axes) {
            for (const Vec3 axisB : boxB.axes) {
                if (!TestAxis(boxA, boxB, centerDelta, Cross(axisA, axisB),
                        penetration, normal)) return false;
            }
        }
        if (Length(normal) < 0.5f) return false;

        const Aabb boundsA = BoxBounds(boxA);
        const Aabb boundsB = BoxBounds(boxB);
        point = Scale(Add(
            SupportFaceCenter(boxA, normal),
            SupportFaceCenter(boxB, Scale(normal, -1.0f))), 0.5f);
        const float minX = std::max(boundsA.minimum.x, boundsB.minimum.x);
        const float maxX = std::min(boundsA.maximum.x, boundsB.maximum.x);
        const float minY = std::max(boundsA.minimum.y, boundsB.minimum.y);
        const float maxY = std::min(boundsA.maximum.y, boundsB.maximum.y);
        const float minZ = std::max(boundsA.minimum.z, boundsB.minimum.z);
        const float maxZ = std::min(boundsA.maximum.z, boundsB.maximum.z);
        point.x = (minX + maxX) * 0.5f;
        point.y = (minY + maxY) * 0.5f;
        point.z = (minZ + maxZ) * 0.5f;
        const float supportPlane = 0.5f * (
            Dot(SupportFaceCenter(boxA, normal), normal) +
            Dot(SupportFaceCenter(boxB, Scale(normal, -1.0f)), normal));
        point = Add(point, Scale(normal, supportPlane - Dot(point, normal)));
        return true;
    }

    static Vec3 VelocityAtPoint(const DynamicBody& body, Vec3 point) {
        return Add(body.velocity, Cross(
            body.angularVelocity, Subtract(point, CenterOfMassPosition(body))));
    }

    static Vec3 RelativeVelocity(const Contact& contact) {
        const Vec3 velocityA = VelocityAtPoint(*contact.bodyA, contact.point);
        const Vec3 velocityB = contact.bodyB
            ? VelocityAtPoint(*contact.bodyB, contact.point)
            : Vec3{};
        return Subtract(velocityB, velocityA);
    }

    static float EffectiveMass(const Contact& contact, Vec3 direction) {
        const Vec3 rA = Subtract(
            contact.point, CenterOfMassPosition(*contact.bodyA));
        const Vec3 angularA = InverseInertiaWorld(*contact.bodyA, Cross(rA, direction));
        float inverseMass = 1.0f / contact.bodyA->mass +
            Dot(Cross(angularA, rA), direction);
        if (contact.bodyB) {
            const Vec3 rB = Subtract(
                contact.point, CenterOfMassPosition(*contact.bodyB));
            const Vec3 angularB = InverseInertiaWorld(*contact.bodyB, Cross(rB, direction));
            inverseMass += 1.0f / contact.bodyB->mass +
                Dot(Cross(angularB, rB), direction);
        }
        return inverseMass > 1e-8f ? 1.0f / inverseMass : 0.0f;
    }

    static void ApplyPairImpulse(Contact& contact, Vec3 impulseOnA) {
        ApplyImpulseAtPointInternal(*contact.bodyA, impulseOnA, contact.point);
        if (contact.bodyB) {
            ApplyImpulseAtPointInternal(
                *contact.bodyB, Scale(impulseOnA, -1.0f), contact.point);
        }
    }

    static void SolveVelocity(Contact& contact) {
        const Vec3 relativeVelocity = RelativeVelocity(contact);
        const float normalVelocity = Dot(relativeVelocity, contact.normal);
        const float normalMass = EffectiveMass(contact, contact.normal);
        if (normalMass <= 0.0f) return;

        const float impulseDelta =
            (contact.restitutionTarget - normalVelocity) * normalMass;
        const float nextImpulse = std::max(0.0f, contact.normalImpulse + impulseDelta);
        const float appliedImpulse = nextImpulse - contact.normalImpulse;
        contact.normalImpulse = nextImpulse;
        if (appliedImpulse != 0.0f) {
            ApplyPairImpulse(contact, Scale(contact.normal, -appliedImpulse));
        }

        if (contact.normalImpulse > 0.0f && contact.normal.y < -0.5f) {
            contact.bodyA->grounded = true;
        }
        if (contact.normalImpulse > 0.0f && contact.bodyB &&
            contact.normal.y > 0.5f) {
            contact.bodyB->grounded = true;
        }

        const Vec3 afterNormal = RelativeVelocity(contact);
        const Vec3 tangentVelocity = Subtract(
            afterNormal, Scale(contact.normal, Dot(afterNormal, contact.normal)));
        const float tangentSpeed = Length(tangentVelocity);
        if (tangentSpeed <= 1e-6f) return;
        const Vec3 tangent = Scale(tangentVelocity, 1.0f / tangentSpeed);
        const float tangentMass = EffectiveMass(contact, tangent);
        if (tangentMass <= 0.0f) return;

        const Vec3 candidate = Add(
            contact.tangentImpulse, Scale(tangent, tangentSpeed * tangentMass));
        const float maximumFrictionImpulse = contact.friction * contact.normalImpulse;
        const float candidateLength = Length(candidate);
        const Vec3 nextTangentImpulse = candidateLength > maximumFrictionImpulse &&
            candidateLength > 1e-8f
            ? Scale(candidate, maximumFrictionImpulse / candidateLength)
            : candidate;
        const Vec3 frictionDelta = Subtract(nextTangentImpulse, contact.tangentImpulse);
        contact.tangentImpulse = nextTangentImpulse;
        if (Length(frictionDelta) > 0.0f) ApplyPairImpulse(contact, frictionDelta);
    }

    static void CorrectPosition(Contact& contact) {
        if (contact.penetration <= contact.penetrationSlop) return;
        const float inverseMassA = 1.0f / contact.bodyA->mass;
        const float inverseMassB = contact.bodyB ? 1.0f / contact.bodyB->mass : 0.0f;
        const float inverseMassSum = inverseMassA + inverseMassB;
        if (inverseMassSum <= 0.0f) return;
        const float correction = std::min(
            (contact.penetration - contact.penetrationSlop) * 0.8f, 0.2f);
        const Vec3 correctionA = Scale(
            contact.normal, correction * inverseMassA / inverseMassSum);
        contact.bodyA->position = Subtract(contact.bodyA->position, correctionA);
        if (contact.bodyB) {
            const Vec3 correctionB = Scale(
                contact.normal, correction * inverseMassB / inverseMassSum);
            contact.bodyB->position = Add(contact.bodyB->position, correctionB);
        }
        contact.penetration -= correction;
    }

    static void ConfigureContact(Contact& contact) {
        const float initialNormalVelocity = Dot(RelativeVelocity(contact), contact.normal);
        if (initialNormalVelocity < -1.0f) {
            contact.restitutionTarget =
                -contact.restitution * initialNormalVelocity;
        }
    }

    static bool IsAxisAlignedForToi(const DynamicBody& body) {
        constexpr float tolerance = 1e-5f;
        return body.sphere || (!body.wedge &&
            std::abs(body.rotation.x) <= tolerance &&
            std::abs(body.rotation.y) <= tolerance &&
            std::abs(body.rotation.z) <= tolerance &&
            std::abs(body.angularVelocity.x) <= tolerance &&
            std::abs(body.angularVelocity.y) <= tolerance &&
            std::abs(body.angularVelocity.z) <= tolerance);
    }

    static bool SweptAabbTime(
        Vec3 relativePosition,
        Vec3 relativeVelocity,
        Vec3 combinedHalfExtents,
        float duration,
        float& time) {
        const std::array<float, 3> positions{
            relativePosition.x, relativePosition.y, relativePosition.z
        };
        const std::array<float, 3> velocities{
            relativeVelocity.x, relativeVelocity.y, relativeVelocity.z
        };
        const std::array<float, 3> extents{
            combinedHalfExtents.x, combinedHalfExtents.y, combinedHalfExtents.z
        };
        bool initiallyOverlapping = true;
        float enter = -std::numeric_limits<float>::max();
        float exit = duration;
        for (size_t axis = 0; axis < positions.size(); ++axis) {
            if (std::abs(positions[axis]) >= extents[axis]) {
                initiallyOverlapping = false;
            }
            if (std::abs(velocities[axis]) < 1e-8f) {
                if (std::abs(positions[axis]) >= extents[axis]) return false;
                continue;
            }
            float first = (-extents[axis] - positions[axis]) / velocities[axis];
            float second = (extents[axis] - positions[axis]) / velocities[axis];
            if (first > second) std::swap(first, second);
            enter = std::max(enter, first);
            exit = std::min(exit, second);
            if (enter > exit) return false;
        }
        if (initiallyOverlapping || enter < 0.0f ||
            exit < 0.0f || enter > duration) return false;
        time = enter;
        return true;
    }

    static bool SweptSphereTime(
        Vec3 relativePosition,
        Vec3 relativeVelocity,
        float combinedRadius,
        float duration,
        float& time) {
        const float velocitySquared = Dot(relativeVelocity, relativeVelocity);
        const float offsetVelocity = Dot(relativePosition, relativeVelocity);
        const float radiusSquared = combinedRadius * combinedRadius;
        const float distanceSquared = Dot(relativePosition, relativePosition);
        if (!std::isfinite(velocitySquared) || velocitySquared <= 1e-12f ||
            !std::isfinite(offsetVelocity) || offsetVelocity >= 0.0f ||
            !std::isfinite(radiusSquared) || radiusSquared <= 0.0f ||
            !std::isfinite(distanceSquared) || distanceSquared <= radiusSquared) {
            return false;
        }

        const float discriminant = offsetVelocity * offsetVelocity -
            velocitySquared * (distanceSquared - radiusSquared);
        if (!std::isfinite(discriminant) || discriminant < 0.0f) return false;
        const float impactTime =
            (-offsetVelocity - std::sqrt(discriminant)) / velocitySquared;
        if (!std::isfinite(impactTime) || impactTime < 0.0f ||
            impactTime > duration) {
            return false;
        }
        time = impactTime;
        return true;
    }

    static bool FindTerrainToi(
        const DynamicBody& body,
        float duration,
        const CollisionWorld& world,
        float& time) {
        float initialHeight = 0.0f;
        if (!world.SampleTerrainHeight(
                body.position.x, body.position.z, initialHeight)) return false;
        const float verticalExtent = DynamicBodyWorldHalfExtents(body).y;
        const float initialSeparation =
            body.position.y - verticalExtent - initialHeight;
        if (initialSeparation <= 0.0f) return false;

        float cellSize = std::numeric_limits<float>::max();
        for (const TerrainSurface& terrain : world.TerrainSurfaces()) {
            if (terrain.resolution < 2) continue;
            const float intervals = static_cast<float>(terrain.resolution - 1);
            const float cellU = std::hypot(terrain.axisU.x, terrain.axisU.z) / intervals;
            const float cellV = std::hypot(terrain.axisV.x, terrain.axisV.z) / intervals;
            if (cellU > 1e-6f && cellV > 1e-6f) {
                cellSize = std::min(cellSize, std::min(cellU, cellV));
            }
        }
        if (!std::isfinite(cellSize)) cellSize = 1.0f;

        const float horizontalDistance = std::hypot(body.velocity.x, body.velocity.z) * duration;
        const float requestedSamples =
            std::ceil(horizontalDistance / (cellSize * 0.5f));
        const int sampleCount = !std::isfinite(requestedSamples) || requestedSamples >= 4096.0f
            ? 4096
            : std::max(1, static_cast<int>(requestedSamples));
        float previousTime = 0.0f;
        for (int sample = 1; sample <= sampleCount; ++sample) {
            const float sampleTime = duration *
                static_cast<float>(sample) / static_cast<float>(sampleCount);
            const float x = body.position.x + body.velocity.x * sampleTime;
            const float z = body.position.z + body.velocity.z * sampleTime;
            float terrainHeight = 0.0f;
            if (!world.SampleTerrainHeight(x, z, terrainHeight)) {
                previousTime = sampleTime;
                continue;
            }
            const float y = body.position.y + body.velocity.y * sampleTime -
                (body.useGravity ? 0.5f * kGravity * sampleTime * sampleTime : 0.0f);
            const float separation = y - verticalExtent - terrainHeight;
            if (separation <= 0.0f) {
                float lower = previousTime;
                float upper = sampleTime;
                for (int iteration = 0; iteration < 20; ++iteration) {
                    const float middle = (lower + upper) * 0.5f;
                    const float middleX = body.position.x + body.velocity.x * middle;
                    const float middleZ = body.position.z + body.velocity.z * middle;
                    float middleHeight = 0.0f;
                    if (!world.SampleTerrainHeight(middleX, middleZ, middleHeight)) {
                        lower = middle;
                        continue;
                    }
                    const float middleY = body.position.y + body.velocity.y * middle -
                        (body.useGravity ? 0.5f * kGravity * middle * middle : 0.0f);
                    if (middleY - verticalExtent - middleHeight > 0.0f) {
                        lower = middle;
                    } else {
                        upper = middle;
                    }
                }
                time = upper;
                return true;
            }
            previousTime = sampleTime;
        }
        return false;
    }

    bool FindEarliestToi(
        const std::vector<DynamicBody*>& bodies,
        float duration,
        const CollisionWorld& world,
        float& earliest,
        bool& supported) {
        bool found = false;
        supported = true;
        earliest = duration;
        for (DynamicBody* body : bodies) {
            if (!IsAxisAlignedForToi(*body)) {
                supported = false;
                return false;
            }
            const Vec3 acceleration{
                0.0f, body->useGravity ? -kGravity : 0.0f, 0.0f
            };
            const Vec3 averageVelocity = Add(
                body->velocity, Scale(acceleration, duration * 0.5f));
            const Vec3 displacement = Add(
                Scale(body->velocity, duration),
                Scale(acceleration, 0.5f * duration * duration));
            const Vec3 halfExtents = DynamicBodyWorldHalfExtents(*body);
            const Vec3 destination = Add(body->position, displacement);
            const Aabb swept{
                { std::min(body->position.x, destination.x) - halfExtents.x - kContactTolerance,
                  std::min(body->position.y, destination.y) - halfExtents.y - kContactTolerance,
                  std::min(body->position.z, destination.z) - halfExtents.z - kContactTolerance },
                { std::max(body->position.x, destination.x) + halfExtents.x + kContactTolerance,
                  std::max(body->position.y, destination.y) + halfExtents.y + kContactTolerance,
                  std::max(body->position.z, destination.z) + halfExtents.z + kContactTolerance }
            };
            world.QueryColliders(swept, candidates_);
            for (const Aabb* collider : candidates_) {
                if (!collider || collider->dynamicBody || collider->playerOnly) continue;
                if (collider->shape == ColliderShape::Sphere && body->sphere) {
                    float time = duration;
                    if (SweptSphereTime(
                            Subtract(body->position, collider->segmentStart),
                            averageVelocity,
                            DynamicBodySphereRadius(*body) + collider->radius,
                            duration,
                            time) &&
                        time < earliest) {
                        earliest = time;
                        found = true;
                    }
                    continue;
                }
                if (collider->shape != ColliderShape::Box || collider->wedge) {
                    supported = false;
                    return false;
                }
                const Vec3 center = Scale(
                    Add(collider->minimum, collider->maximum), 0.5f);
                const Vec3 half = Scale(
                    Subtract(collider->maximum, collider->minimum), 0.5f);
                float time = duration;
                if (SweptAabbTime(
                        Subtract(body->position, center), averageVelocity,
                        Add(halfExtents, half), duration, time) &&
                    time < earliest) {
                    earliest = time;
                    found = true;
                }
            }
            float terrainTime = duration;
            if (FindTerrainToi(*body, duration, world, terrainTime) &&
                terrainTime < earliest) {
                earliest = terrainTime;
                found = true;
            }
        }

        for (size_t index = 0; index < bodies.size(); ++index) {
            const DynamicBody& left = *bodies[index];
            const Vec3 leftAcceleration{
                0.0f, left.useGravity ? -kGravity : 0.0f, 0.0f
            };
            const Vec3 leftDisplacement = Add(
                Scale(left.velocity, duration),
                Scale(leftAcceleration, 0.5f * duration * duration));
            const Aabb leftSwept{
                { std::min(left.position.x, left.position.x + leftDisplacement.x) -
                      DynamicBodyWorldHalfExtents(left).x - kContactTolerance,
                  std::min(left.position.y, left.position.y + leftDisplacement.y) -
                      DynamicBodyWorldHalfExtents(left).y - kContactTolerance,
                  std::min(left.position.z, left.position.z + leftDisplacement.z) -
                      DynamicBodyWorldHalfExtents(left).z - kContactTolerance },
                { std::max(left.position.x, left.position.x + leftDisplacement.x) +
                      DynamicBodyWorldHalfExtents(left).x + kContactTolerance,
                  std::max(left.position.y, left.position.y + leftDisplacement.y) +
                      DynamicBodyWorldHalfExtents(left).y + kContactTolerance,
                  std::max(left.position.z, left.position.z + leftDisplacement.z) +
                      DynamicBodyWorldHalfExtents(left).z + kContactTolerance }
            };
            for (size_t other = index + 1; other < bodies.size(); ++other) {
                const DynamicBody& right = *bodies[other];
                const Vec3 rightAcceleration{
                    0.0f, right.useGravity ? -kGravity : 0.0f, 0.0f
                };
                const Vec3 rightDisplacement = Add(
                    Scale(right.velocity, duration),
                    Scale(rightAcceleration, 0.5f * duration * duration));
                const Aabb rightSwept{
                    { std::min(right.position.x, right.position.x + rightDisplacement.x) -
                          DynamicBodyWorldHalfExtents(right).x - kContactTolerance,
                      std::min(right.position.y, right.position.y + rightDisplacement.y) -
                          DynamicBodyWorldHalfExtents(right).y - kContactTolerance,
                      std::min(right.position.z, right.position.z + rightDisplacement.z) -
                          DynamicBodyWorldHalfExtents(right).z - kContactTolerance },
                    { std::max(right.position.x, right.position.x + rightDisplacement.x) +
                          DynamicBodyWorldHalfExtents(right).x + kContactTolerance,
                      std::max(right.position.y, right.position.y + rightDisplacement.y) +
                          DynamicBodyWorldHalfExtents(right).y + kContactTolerance,
                      std::max(right.position.z, right.position.z + rightDisplacement.z) +
                          DynamicBodyWorldHalfExtents(right).z + kContactTolerance }
                };
                if (!AabbIntersects(leftSwept, rightSwept)) continue;
                if (!IsAxisAlignedForToi(right)) {
                    supported = false;
                    return false;
                }
                const Vec3 relativeVelocity = Add(
                    Subtract(left.velocity, right.velocity),
                    Scale(Subtract(leftAcceleration, rightAcceleration), duration * 0.5f));
                float time = duration;
                if (SweptAabbTime(
                        Subtract(left.position, right.position), relativeVelocity,
                        Add(
                            DynamicBodyWorldHalfExtents(left),
                            DynamicBodyWorldHalfExtents(right)),
                        duration, time) &&
                    time < earliest) {
                    earliest = time;
                    found = true;
                }
            }
        }
        return found;
    }

    void ResolveStaticSweeps(
        const std::vector<DynamicBody*>& bodies,
        float delta,
        const CollisionWorld& world) {
        for (DynamicBody* body : bodies) {
            if (body->wedge || body->sphere || body->restitution > 0.0f) continue;
            const Vec3 halfExtent = DynamicBodyWorldHalfExtents(*body);
            const Vec3 displacement = Scale(body->velocity, delta);
            Aabb swept{
                { std::min(body->position.x - halfExtent.x,
                      body->position.x + displacement.x - halfExtent.x) - kContactTolerance,
                  std::min(body->position.y - halfExtent.y,
                      body->position.y + displacement.y - halfExtent.y) - kContactTolerance,
                  std::min(body->position.z - halfExtent.z,
                      body->position.z + displacement.z - halfExtent.z) - kContactTolerance },
                { std::max(body->position.x + halfExtent.x,
                      body->position.x + displacement.x + halfExtent.x) + kContactTolerance,
                  std::max(body->position.y + halfExtent.y,
                      body->position.y + displacement.y + halfExtent.y) + kContactTolerance,
                  std::max(body->position.z + halfExtent.z,
                      body->position.z + displacement.z + halfExtent.z) + kContactTolerance }
            };
            world.QueryColliders(swept, candidates_);
            float earliest = 1.0f;
            const Aabb* hit = nullptr;
            int hitAxis = -1;
            float hitSign = 0.0f;
            for (const Aabb* collider : candidates_) {
                if (!collider || collider->dynamicBody || collider->playerOnly ||
                    collider->shape == ColliderShape::TriangleMesh ||
                    collider->wedge || collider->shape != ColliderShape::Box) continue;
                const Vec3 colliderExtent =
                    Scale(Subtract(collider->maximum, collider->minimum), 0.5f);
                const Vec3 colliderCenter =
                    Scale(Add(collider->maximum, collider->minimum), 0.5f);
                const Vec3 expandedExtent = Add(halfExtent, colliderExtent);
                const Vec3 start = body->position;
                if (std::abs(start.x - colliderCenter.x) < expandedExtent.x &&
                    std::abs(start.y - colliderCenter.y) < expandedExtent.y &&
                    std::abs(start.z - colliderCenter.z) < expandedExtent.z) continue;
                float entry = 0.0f;
                float exit = 1.0f;
                int entryAxis = -1;
                float entrySign = 0.0f;
                bool missed = false;
                for (int axis = 0; axis < 3; ++axis) {
                    const float position = axis == 0 ? start.x :
                        (axis == 1 ? start.y : start.z);
                    const float center = axis == 0 ? colliderCenter.x :
                        (axis == 1 ? colliderCenter.y : colliderCenter.z);
                    const float travel = axis == 0 ? displacement.x :
                        (axis == 1 ? displacement.y : displacement.z);
                    const float extent = axis == 0 ? expandedExtent.x :
                        (axis == 1 ? expandedExtent.y : expandedExtent.z);
                    if (std::abs(travel) < 1e-8f) {
                        if (std::abs(position - center) >= extent) missed = true;
                        continue;
                    }
                    float nearTime = (center - extent - position) / travel;
                    float farTime = (center + extent - position) / travel;
                    float sign = -1.0f;
                    if (nearTime > farTime) {
                        std::swap(nearTime, farTime);
                        sign = 1.0f;
                    }
                    if (nearTime > entry) {
                        entry = nearTime;
                        entryAxis = axis;
                        entrySign = sign;
                    }
                    exit = std::min(exit, farTime);
                    if (entry > exit) missed = true;
                }
                if (missed || entryAxis < 0 || entry < 0.0f ||
                    entry > earliest || entry > 1.0f) continue;
                earliest = entry;
                hit = collider;
                hitAxis = entryAxis;
                hitSign = entrySign;
            }
            if (!hit || hitAxis < 0) continue;
            const float safeTime = std::max(0.0f, earliest - 1e-4f);
            body->position = Add(body->position, Scale(displacement, safeTime));
            float& normalVelocity = hitAxis == 0 ? body->velocity.x :
                (hitAxis == 1 ? body->velocity.y : body->velocity.z);
            if (normalVelocity * hitSign < 0.0f) normalVelocity = 0.0f;
        }
    }

    void BuildContacts(
        const std::vector<DynamicBody*>& bodies,
        const CollisionWorld& world) {
        contacts_.clear();
        for (DynamicBody* body : bodies) {
            const Aabb query = Expand(DynamicBodyBounds(*body), kContactTolerance);
            world.QueryColliders(query, candidates_);
            const OrientedBox bodyBox = MakeBox(*body);
            for (const Aabb* collider : candidates_) {
                if (!collider || collider->dynamicBody || collider->playerOnly ||
                    collider->shape == ColliderShape::TriangleMesh) continue;
                Contact contact;
                contact.bodyA = body;
                if (!FindContact(
                        bodyBox, MakeBox(*collider), contact.normal,
                        contact.penetration, contact.point)) continue;
                contact.friction = collider->ice
                    ? body->friction * 0.1f
                    : body->friction;
                contact.restitution = std::min(
                    body->restitution, collider->restitution);
                AddContactManifold(contact, bodyBox, MakeBox(*collider));
            }
            AddTerrainContact(*body, world);
        }

        for (size_t index = 0; index < bodies.size(); ++index) {
            for (size_t other = index + 1; other < bodies.size(); ++other) {
                DynamicBody* bodyA = bodies[index];
                DynamicBody* bodyB = bodies[other];
                const Aabb boundsA = DynamicBodyBounds(*bodyA);
                const Aabb boundsB = DynamicBodyBounds(*bodyB);
                if (!AabbOverlaps(boundsA, boundsB, kContactTolerance)) continue;
                Contact contact;
                contact.bodyA = bodyA;
                contact.bodyB = bodyB;
                if (!FindContact(
                        MakeBox(*bodyA), MakeBox(*bodyB), contact.normal,
                        contact.penetration, contact.point)) continue;
                contact.friction = std::sqrt(
                    std::max(0.0f, bodyA->friction * bodyB->friction));
                contact.restitution = std::min(
                    bodyA->restitution, bodyB->restitution);
                AddContactManifold(contact, MakeBox(*bodyA), MakeBox(*bodyB));
            }
        }
    }

    void AddContactManifold(
        Contact contact,
        const OrientedBox& boxA,
        const OrientedBox& boxB) {
        const Vec3 normalAbs{
            std::abs(contact.normal.x),
            std::abs(contact.normal.y),
            std::abs(contact.normal.z)
        };
        int normalAxis = -1;
        if (normalAbs.x > 0.98f) normalAxis = 0;
        else if (normalAbs.y > 0.98f) normalAxis = 1;
        else if (normalAbs.z > 0.98f) normalAxis = 2;
        if (normalAxis < 0) {
            ConfigureContact(contact);
            contacts_.push_back(contact);
            return;
        }

        const Aabb boundsA = BoxBounds(boxA);
        const Aabb boundsB = BoxBounds(boxB);
        float minimum[3] = {
            std::max(boundsA.minimum.x, boundsB.minimum.x),
            std::max(boundsA.minimum.y, boundsB.minimum.y),
            std::max(boundsA.minimum.z, boundsB.minimum.z)
        };
        float maximum[3] = {
            std::min(boundsA.maximum.x, boundsB.maximum.x),
            std::min(boundsA.maximum.y, boundsB.maximum.y),
            std::min(boundsA.maximum.z, boundsB.maximum.z)
        };
        const float supportPlane = Dot(contact.point, contact.normal);
        std::array<int, 2> tangentAxes{};
        int tangentIndex = 0;
        for (int axis = 0; axis < 3; ++axis) {
            if (axis != normalAxis) tangentAxes[tangentIndex++] = axis;
        }
        std::array<std::array<float, 2>, 2> coordinates{};
        std::array<size_t, 2> coordinateCounts{};
        for (size_t tangent = 0; tangent < 2; ++tangent) {
            const int axis = tangentAxes[tangent];
            if (maximum[axis] - minimum[axis] <= 0.005f) {
                coordinates[tangent][0] = (minimum[axis] + maximum[axis]) * 0.5f;
                coordinateCounts[tangent] = 1;
            } else {
                coordinates[tangent] = { minimum[axis], maximum[axis] };
                coordinateCounts[tangent] = 2;
            }
        }
        const size_t manifoldSize =
            coordinateCounts[0] * coordinateCounts[1];
        contact.penetration /= static_cast<float>(manifoldSize);
        contact.penetrationSlop /= static_cast<float>(manifoldSize);
        for (size_t first = 0; first < coordinateCounts[0]; ++first) {
            for (size_t second = 0; second < coordinateCounts[1]; ++second) {
                Contact pointContact = contact;
                float components[3] = {
                    contact.point.x, contact.point.y, contact.point.z
                };
                components[tangentAxes[0]] = coordinates[0][first];
                components[tangentAxes[1]] = coordinates[1][second];
                pointContact.point = { components[0], components[1], components[2] };
                pointContact.point = Add(
                    pointContact.point,
                    Scale(contact.normal,
                        supportPlane - Dot(pointContact.point, contact.normal)));
                ConfigureContact(pointContact);
                contacts_.push_back(pointContact);
            }
        }
    }

    void AddTerrainContact(DynamicBody& body, const CollisionWorld& world) {
        if (world.TerrainCount() == 0) return;
        const OrientedBox box = MakeBox(body);
        std::array<Vec3, 8> vertices{};
        size_t vertexIndex = 0;
        for (float x : { -1.0f, 1.0f }) {
            for (float y : { -1.0f, 1.0f }) {
                for (float z : { -1.0f, 1.0f }) {
                    vertices[vertexIndex++] = Add(
                        box.center,
                        Add(
                            Add(
                                Scale(box.axes[0], x * box.halfExtents.x),
                                Scale(box.axes[1], y * box.halfExtents.y)),
                            Scale(box.axes[2], z * box.halfExtents.z)));
                }
            }
        }
        float minimumY = std::numeric_limits<float>::max();
        for (const Vec3 vertex : vertices) minimumY = std::min(minimumY, vertex.y);
        std::vector<Contact> terrainContacts;
        for (const Vec3 vertex : vertices) {
            if (vertex.y > minimumY + 1e-4f) continue;
            float height = 0.0f;
            if (!world.SampleTerrainHeight(vertex.x, vertex.z, height) ||
                vertex.y > height + kContactTolerance) continue;
            const float slopeSample = 0.05f;
            float left = height;
            float right = height;
            float back = height;
            float front = height;
            world.SampleTerrainHeight(vertex.x - slopeSample, vertex.z, left);
            world.SampleTerrainHeight(vertex.x + slopeSample, vertex.z, right);
            world.SampleTerrainHeight(vertex.x, vertex.z - slopeSample, back);
            world.SampleTerrainHeight(vertex.x, vertex.z + slopeSample, front);
            const Vec3 surfaceNormal = Normalize({
                left - right, 2.0f * slopeSample, back - front
            });
            Contact contact;
            contact.bodyA = &body;
            contact.normal = Scale(surfaceNormal, -1.0f);
            contact.point = { vertex.x, height, vertex.z };
            contact.penetration = std::max(0.0f, height - vertex.y);
            contact.friction = body.friction;
            contact.restitution = body.restitution;
            terrainContacts.push_back(contact);
        }
        if (terrainContacts.empty()) return;
        const float contactScale = 1.0f / static_cast<float>(terrainContacts.size());
        for (Contact& contact : terrainContacts) {
            contact.penetration *= contactScale;
            contact.penetrationSlop *= contactScale;
            ConfigureContact(contact);
            contacts_.push_back(contact);
        }
    }

    void SolveVelocityConstraints() {
        for (int iteration = 0; iteration < kVelocityIterations; ++iteration) {
            for (Contact& contact : contacts_) SolveVelocity(contact);
        }
    }

    void SolvePositionConstraints() {
        for (int iteration = 0; iteration < kPositionIterations; ++iteration) {
            for (Contact& contact : contacts_) CorrectPosition(contact);
        }
    }

    static void ApplyAirDamping(
        const std::vector<DynamicBody*>& bodies,
        float delta) {
        constexpr float angularDamping = 0.05f;
        const float factor = 1.0f / (1.0f + angularDamping * delta);
        for (DynamicBody* body : bodies) {
            body->angularVelocity = Scale(body->angularVelocity, factor);
        }
    }

    static void ClearRestingVelocities(const std::vector<DynamicBody*>& bodies) {
        for (DynamicBody* body : bodies) {
            if (!body->grounded) continue;
            if (Length(body->velocity) < 0.01f) body->velocity = {};
            if (Length(body->angularVelocity) < 0.01f) body->angularVelocity = {};
        }
    }

    static Aabb Expand(Aabb bounds, float amount) {
        const Vec3 margin{ amount, amount, amount };
        bounds.minimum = Subtract(bounds.minimum, margin);
        bounds.maximum = Add(bounds.maximum, margin);
        return bounds;
    }

    static bool AabbOverlaps(const Aabb& left, const Aabb& right, float margin) {
        return left.minimum.x <= right.maximum.x + margin &&
            left.maximum.x + margin >= right.minimum.x &&
            left.minimum.y <= right.maximum.y + margin &&
            left.maximum.y + margin >= right.minimum.y &&
            left.minimum.z <= right.maximum.z + margin &&
            left.maximum.z + margin >= right.minimum.z;
    }

    struct BackendSnapshot {
        Vec3 position{};
        Vec3 velocity{};
        Vec3 rotation{};
        Vec3 angularVelocity{};
        Vec3 halfExtents{};
        bool wedge = false;
        bool sphere = false;
        float mass = 0.0f;
        float friction = 0.0f;
        float restitution = 0.0f;
        bool useGravity = true;
    };

    static rp_vec3 ToRp(Vec3 value) {
        return { value.x, value.y, value.z };
    }

    static Vec3 FromRp(rp_vec3 value) {
        return { value.x, value.y, value.z };
    }

    static bool Near(Vec3 left, Vec3 right) {
        constexpr float tolerance = 1e-5f;
        return std::abs(left.x - right.x) <= tolerance &&
            std::abs(left.y - right.y) <= tolerance &&
            std::abs(left.z - right.z) <= tolerance;
    }

    static rp_quat RotationQuaternion(Vec3 rotation) {
        return rp_quat_from_euler(rotation.x, rotation.y, rotation.z);
    }

    static Vec3 RotationEuler(rp_quat rotation) {
        Vec3 result{};
        rp_quat_to_euler(rotation, &result.x, &result.y, &result.z);
        return result;
    }

    static rp_quat BoxRotation(const Aabb& collider) {
        Vec3 x = collider.orientedAxes[0];
        Vec3 y = collider.orientedAxes[1];
        Vec3 z = collider.orientedAxes[2];
        const Vec3 cross{
            x.y * y.z - x.z * y.y,
            x.z * y.x - x.x * y.z,
            x.x * y.y - x.y * y.x
        };
        if (cross.x * z.x + cross.y * z.y + cross.z * z.z < 0.0f) {
            z = { -z.x, -z.y, -z.z };
        }
        const float m00 = x.x, m01 = y.x, m02 = z.x;
        const float m10 = x.y, m11 = y.y, m12 = z.y;
        const float m20 = x.z, m21 = y.z, m22 = z.z;
        rp_quat q{};
        const float trace = m00 + m11 + m22;
        if (trace > 0.0f) {
            const float scale = std::sqrt(trace + 1.0f) * 2.0f;
            q.w = 0.25f * scale;
            q.x = (m21 - m12) / scale;
            q.y = (m02 - m20) / scale;
            q.z = (m10 - m01) / scale;
        } else if (m00 > m11 && m00 > m22) {
            const float scale = std::sqrt(1.0f + m00 - m11 - m22) * 2.0f;
            q.w = (m21 - m12) / scale;
            q.x = 0.25f * scale;
            q.y = (m01 + m10) / scale;
            q.z = (m02 + m20) / scale;
        } else if (m11 > m22) {
            const float scale = std::sqrt(1.0f + m11 - m00 - m22) * 2.0f;
            q.w = (m02 - m20) / scale;
            q.x = (m01 + m10) / scale;
            q.y = 0.25f * scale;
            q.z = (m12 + m21) / scale;
        } else {
            const float scale = std::sqrt(1.0f + m22 - m00 - m11) * 2.0f;
            q.w = (m10 - m01) / scale;
            q.x = (m02 + m20) / scale;
            q.y = (m12 + m21) / scale;
            q.z = 0.25f * scale;
        }
        return q;
    }

    static BackendSnapshot Capture(const DynamicBody& body) {
        return {
            body.position, body.velocity, body.rotation, body.angularVelocity,
            body.halfExtents, body.wedge, body.sphere, body.mass, body.friction, body.restitution,
            body.useGravity
        };
    }

    bool BackendMatches(
        const std::vector<DynamicBody*>& bodies,
        const CollisionWorld& world) const {
        if (!backend_ || backendWorld_ != &world ||
            backendRevision_ != world.Revision() ||
            backendBodyIds_.size() != bodies.size()) return false;
        for (const DynamicBody* body : bodies) {
            const auto bodyId = backendBodyIds_.find(body);
            const auto snapshot = backendSnapshots_.find(body);
            if (bodyId == backendBodyIds_.end() || snapshot == backendSnapshots_.end() ||
                snapshot->second.wedge != body->wedge ||
                snapshot->second.sphere != body->sphere) return false;
        }
        return true;
    }

    bool StepBackend(
        const std::vector<DynamicBody*>& bodies,
        float delta,
        const CollisionWorld& world) {
        if (!BackendMatches(bodies, world) && !RebuildBackend(bodies, world)) return false;
        for (DynamicBody* body : bodies) {
            const rp_body_id id = backendBodyIds_.at(body);
            BackendSnapshot& previous = backendSnapshots_.at(body);
            if (!Near(body->position, previous.position)) {
                rp_body_set_position(backend_, id, ToRp(body->position));
            }
            if (!Near(body->rotation, previous.rotation)) {
                rp_body_set_rotation(backend_, id, RotationQuaternion(body->rotation));
            }
            if (!Near(body->velocity, previous.velocity)) {
                rp_body_set_velocity(backend_, id, ToRp(body->velocity));
            }
            if (!Near(body->angularVelocity, previous.angularVelocity)) {
                rp_body_set_angular_velocity(backend_, id, ToRp(body->angularVelocity));
            }
            if (!Near(body->halfExtents, previous.halfExtents)) {
                if (body->sphere) {
                    const float diameter = DynamicBodySphereRadius(*body) * 2.0f;
                    rp_body_set_size(backend_, id, { diameter, diameter, diameter });
                } else {
                    rp_body_set_size(backend_, id, {
                        body->halfExtents.x * 2.0f,
                        body->halfExtents.y * 2.0f,
                        body->halfExtents.z * 2.0f
                    });
                }
            }
            if (body->mass != previous.mass) {
                rp_body_set_density(backend_, id, body->mass / DynamicBodyVolume(*body));
            }
            if (body->friction != previous.friction) {
                rp_body_set_friction(backend_, id, body->friction);
            }
            if (body->restitution != previous.restitution) {
                rp_body_set_elasticity(backend_, id, body->restitution);
            }
            if (body->useGravity != previous.useGravity) {
                rp_body_set_gravity_scale(backend_, id, body->useGravity ? 1.0f : 0.0f);
            }
        }

        const auto synchronizeBodies = [&]() {
            for (DynamicBody* body : bodies) {
                const rp_body_id id = backendBodyIds_.at(body);
                if (!rp_body_alive(backend_, id)) return false;
                body->position = FromRp(rp_body_get_position(backend_, id));
                body->rotation = RotationEuler(rp_body_get_rotation(backend_, id));
                body->velocity = FromRp(rp_body_get_velocity(backend_, id));
                body->angularVelocity = FromRp(rp_body_get_angular_velocity(backend_, id));
                body->grounded = rp_body_get_grounded(backend_, id) != 0;
                if (!ValidBody(*body)) return false;
                backendSnapshots_[body] = Capture(*body);
            }
            return true;
        };

        float remaining = delta;
        int toiEvents = 0;
        while (remaining > 1e-7f) {
            float timeOfImpact = remaining;
            bool supported = true;
            const bool hasToi = FindEarliestToi(
                bodies, remaining, world, timeOfImpact, supported);
            if (!supported) {
                rp_world_step(backend_, remaining);
                remaining = 0.0f;
                if (!synchronizeBodies()) return false;
                break;
            }
            if (!hasToi) {
                rp_world_step_fixed(backend_, remaining);
                remaining = 0.0f;
                if (!synchronizeBodies()) return false;
                break;
            }
            float step = std::min(
                remaining, timeOfImpact +
                    std::min(kToiTimeEpsilon, remaining - timeOfImpact));
            step = std::max(step, std::min(remaining, kToiTimeEpsilon));
            rp_world_step(backend_, step);
            if (!synchronizeBodies()) return false;
            remaining = std::max(0.0f, remaining - step);

            if (++toiEvents >= kMaximumToiEvents && remaining > 1e-7f) {
                rp_world_step(backend_, remaining);
                remaining = 0.0f;
                if (!synchronizeBodies()) return false;
            }
        }

        for (DynamicBody* body : bodies) {
            if (body->wedge) continue;
            const Vec3 halfExtents = DynamicBodyWorldHalfExtents(*body);
            float correction = 0.0f;
            bool terrainContact = false;
            const bool pointLike = body->sphere ||
                (halfExtents.x <= 0.01f && halfExtents.z <= 0.01f);
            if (pointLike) {
                float height = 0.0f;
                if (world.SampleTerrainHeight(body->position.x, body->position.z, height)) {
                    terrainContact = true;
                    correction = height - (body->position.y - halfExtents.y);
                }
            } else {
                for (float x : { -1.0f, 1.0f }) {
                    for (float z : { -1.0f, 1.0f }) {
                        float height = 0.0f;
                        if (!world.SampleTerrainHeight(
                                body->position.x + x * halfExtents.x,
                                body->position.z + z * halfExtents.z,
                                height)) continue;
                        terrainContact = true;
                        correction = std::max(
                            correction, height - (body->position.y - halfExtents.y));
                    }
                }
            }
            if (!terrainContact || (correction <= 0.0f &&
                !(pointLike && body->grounded &&
                    std::abs(correction) <= kContactTolerance))) continue;
            body->position.y += correction;
            body->grounded = true;
            float height = 0.0f;
            world.SampleTerrainHeight(body->position.x, body->position.z, height);
            const float sampleDistance = 0.05f;
            float left = height, right = height, back = height, front = height;
            world.SampleTerrainHeight(body->position.x - sampleDistance, body->position.z, left);
            world.SampleTerrainHeight(body->position.x + sampleDistance, body->position.z, right);
            world.SampleTerrainHeight(body->position.x, body->position.z - sampleDistance, back);
            world.SampleTerrainHeight(body->position.x, body->position.z + sampleDistance, front);
            const Vec3 normal = Normalize({
                left - right, 2.0f * sampleDistance, back - front
            });
            const float normalVelocity = Dot(body->velocity, normal);
            if (normalVelocity < 0.0f) {
                body->velocity = Subtract(
                    body->velocity,
                    Scale(normal, (1.0f + body->restitution) * normalVelocity));
            }
            body->grounded = true;
            const rp_body_id id = backendBodyIds_.at(body);
            rp_body_set_position(backend_, id, ToRp(body->position));
            rp_body_set_velocity(backend_, id, ToRp(body->velocity));
            backendSnapshots_[body] = Capture(*body);
        }
        return true;
    }

    static void SetStaticMaterial(
        rp_world* world, rp_body_id id, float friction, float restitution) {
        if (id == RP_INVALID_BODY) return;
        rp_body_set_friction(world, id, friction);
        rp_body_set_elasticity(world, id, restitution);
    }

    rp_body_id CreateStaticBox(
        rp_world* world, Vec3 size, Vec3 position, rp_quat rotation,
        float friction, float restitution) const {
        rp_body_desc desc = rp_body_desc_default();
        desc.shape = RP_BOX;
        desc.size = ToRp(size);
        desc.position = ToRp(position);
        desc.rotation = rotation;
        desc.anchored = 1;
        desc.friction = friction;
        desc.elasticity = restitution;
        return rp_body_create(world, &desc);
    }

    static void AddMeshRing(
        std::vector<rp_vec3>& vertices,
        Vec3 center,
        Vec3 axisU,
        Vec3 axisV,
        float radius,
        uint32_t segments) {
        constexpr float tau = 6.2831853071795864769f;
        for (uint32_t segment = 0; segment < segments; ++segment) {
            const float angle = tau * static_cast<float>(segment) /
                static_cast<float>(segments);
            const Vec3 point{
                center.x + radius * (axisU.x * std::cos(angle) + axisV.x * std::sin(angle)),
                center.y + radius * (axisU.y * std::cos(angle) + axisV.y * std::sin(angle)),
                center.z + radius * (axisU.z * std::cos(angle) + axisV.z * std::sin(angle))
            };
            vertices.push_back(ToRp(point));
        }
    }

    static void ConnectMeshRings(
        std::vector<uint32_t>& indices, uint32_t first, uint32_t second, uint32_t segments) {
        for (uint32_t segment = 0; segment < segments; ++segment) {
            const uint32_t next = (segment + 1) % segments;
            const uint32_t a = first + segment;
            const uint32_t b = first + next;
            const uint32_t c = second + segment;
            const uint32_t d = second + next;
            indices.insert(indices.end(), { a, b, c, b, d, c });
        }
    }

    static rp_body_id CreateFrustumMesh(
        rp_world* world, Vec3 start, Vec3 end, float startRadius, float endRadius) {
        constexpr uint32_t segments = 16;
        const Vec3 direction = Normalize(Subtract(end, start));
        if (Length(direction) < 1e-6f || !std::isfinite(startRadius) ||
            !std::isfinite(endRadius) || startRadius < 0.0f || endRadius < 0.0f) {
            return RP_INVALID_BODY;
        }
        const Vec3 reference = std::abs(direction.y) < 0.9f
            ? Vec3{ 0.0f, 1.0f, 0.0f }
            : Vec3{ 1.0f, 0.0f, 0.0f };
        const Vec3 axisU = Normalize(Cross(direction, reference));
        const Vec3 axisV = Cross(direction, axisU);
        std::vector<rp_vec3> vertices;
        std::vector<uint32_t> indices;
        AddMeshRing(vertices, start, axisU, axisV, startRadius, segments);
        AddMeshRing(vertices, end, axisU, axisV, endRadius, segments);
        ConnectMeshRings(indices, 0, segments, segments);
        const uint32_t startCenter = static_cast<uint32_t>(vertices.size());
        vertices.push_back(ToRp(start));
        const uint32_t endCenter = static_cast<uint32_t>(vertices.size());
        vertices.push_back(ToRp(end));
        for (uint32_t segment = 0; segment < segments; ++segment) {
            const uint32_t next = (segment + 1) % segments;
            if (startRadius > 0.0f) {
                indices.insert(indices.end(), { startCenter, next, segment });
            }
            if (endRadius > 0.0f) {
                indices.insert(indices.end(), {
                    endCenter, segments + segment, segments + next
                });
            }
        }
        return rp_create_triangle_mesh(
            world, static_cast<uint32_t>(vertices.size()), vertices.data(),
            static_cast<uint32_t>(indices.size()), indices.data(),
            { 0.0f, 0.0f, 0.0f }, rp_quat_identity());
    }

    static rp_body_id CreateCapsuleMesh(
        rp_world* world, Vec3 start, Vec3 end, float radius) {
        constexpr uint32_t segments = 16;
        const Vec3 direction = Normalize(Subtract(end, start));
        if (!std::isfinite(radius) || !(radius > 0.0f)) return RP_INVALID_BODY;
        if (Length(direction) < 1e-6f) {
            return rp_create_ball(world, radius * 2.0f, ToRp(start), 1);
        }
        const Vec3 reference = std::abs(direction.y) < 0.9f
            ? Vec3{ 0.0f, 1.0f, 0.0f }
            : Vec3{ 1.0f, 0.0f, 0.0f };
        const Vec3 axisU = Normalize(Cross(direction, reference));
        const Vec3 axisV = Cross(direction, axisU);
        std::vector<rp_vec3> vertices;
        std::vector<uint32_t> indices;
        constexpr float halfPi = 1.5707963267948966192f;
        for (int step = -3; step <= 0; ++step) {
            const float angle = halfPi * static_cast<float>(step) / 3.0f;
            AddMeshRing(vertices, Add(start, Scale(direction, radius * std::sin(angle))),
                axisU, axisV, radius * std::cos(angle), segments);
        }
        AddMeshRing(vertices, end, axisU, axisV, radius, segments);
        for (int step = 1; step <= 3; ++step) {
            const float angle = halfPi * static_cast<float>(step) / 3.0f;
            AddMeshRing(vertices, Add(end, Scale(direction, radius * std::sin(angle))),
                axisU, axisV, radius * std::cos(angle), segments);
        }
        const uint32_t ringCount = static_cast<uint32_t>(vertices.size()) / segments;
        for (uint32_t ring = 0; ring + 1 < ringCount; ++ring) {
            ConnectMeshRings(indices, ring * segments, (ring + 1) * segments, segments);
        }
        return rp_create_triangle_mesh(
            world, static_cast<uint32_t>(vertices.size()), vertices.data(),
            static_cast<uint32_t>(indices.size()), indices.data(),
            { 0.0f, 0.0f, 0.0f }, rp_quat_identity());
    }

    rp_body_id CreateStaticCollider(rp_world* world, const Aabb& collider) const {
        if (!std::isfinite(collider.restitution)) return RP_INVALID_BODY;
        const Vec3 size = Subtract(collider.maximum, collider.minimum);
        const Vec3 center = Scale(Add(collider.minimum, collider.maximum), 0.5f);
        const float friction = collider.ice ? 0.03f : 0.6f;
        const float restitution = std::clamp(collider.restitution, 0.0f, 1.0f);
        if (collider.shape == ColliderShape::TriangleMesh) {
            if (!collider.triangleMesh ||
                collider.triangleMesh->vertices.size() >
                    std::numeric_limits<uint32_t>::max() ||
                collider.triangleMesh->indices.size() >
                    std::numeric_limits<uint32_t>::max()) return RP_INVALID_BODY;
            std::vector<rp_vec3> vertices;
            vertices.reserve(collider.triangleMesh->vertices.size());
            for (const Vec3& vertex : collider.triangleMesh->vertices) {
                vertices.push_back(ToRp(vertex));
            }
            const rp_body_id id = rp_create_triangle_mesh(
                world,
                static_cast<uint32_t>(vertices.size()), vertices.data(),
                static_cast<uint32_t>(collider.triangleMesh->indices.size()),
                collider.triangleMesh->indices.data(),
                { 0.0f, 0.0f, 0.0f }, rp_quat_identity());
            SetStaticMaterial(world, id, friction, restitution);
            return id;
        }
        if (collider.wedge) {
            const rp_body_id id = rp_create_wedge(world, ToRp(size), ToRp(center), 1);
            SetStaticMaterial(world, id, friction, restitution);
            return id;
        }
        if (collider.shape == ColliderShape::Sphere) {
            const rp_body_id id = rp_create_ball(
                world, collider.radius * 2.0f, ToRp(collider.segmentStart), 1);
            SetStaticMaterial(world, id, friction, restitution);
            return id;
        }
        if (collider.shape == ColliderShape::Capsule) {
            const rp_body_id id = CreateCapsuleMesh(
                world, collider.segmentStart, collider.segmentEnd, collider.radius);
            SetStaticMaterial(world, id, friction, restitution);
            return id;
        }
        if (collider.shape == ColliderShape::Cylinder ||
            collider.shape == ColliderShape::Cone) {
            const rp_body_id id = CreateFrustumMesh(
                world, collider.segmentStart, collider.segmentEnd,
                collider.radius, collider.endRadius);
            SetStaticMaterial(world, id, friction, restitution);
            return id;
        }
        if (collider.shape == ColliderShape::OrientedBox) {
            const Vec3 half = collider.orientedHalfExtents;
            const rp_body_id id = CreateStaticBox(
                world, Scale(half, 2.0f), collider.orientedCenter,
                BoxRotation(collider), friction, restitution);
            return id;
        }
        return CreateStaticBox(
            world, size, center, rp_quat_identity(), friction, restitution);
    }

    bool RebuildBackend(
        const std::vector<DynamicBody*>& bodies,
        const CollisionWorld& world) {
        rp_world_desc desc = rp_world_desc_default();
        desc.gravity = { 0.0f, -kGravity, 0.0f };
        desc.substeps = 4;
        rp_world* nextWorld = rp_world_create(&desc);
        if (!nextWorld) return false;
        std::unordered_set<uint64_t> dynamicIds;
        for (const DynamicBody* body : bodies) {
            if (body->entityId != 0) dynamicIds.insert(body->entityId);
        }
        for (const Aabb& collider : world.Colliders()) {
            if (collider.dynamicBody || collider.playerOnly ||
                (collider.entityId != 0 && dynamicIds.find(collider.entityId) != dynamicIds.end())) {
                continue;
            }
            if (CreateStaticCollider(nextWorld, collider) == RP_INVALID_BODY) {
                rp_world_destroy(nextWorld);
                return false;
            }
        }
        for (const TerrainSurface& terrain : world.TerrainSurfaces()) {
            if (terrain.heights.size() !=
                static_cast<size_t>(terrain.resolution) * terrain.resolution ||
                rp_create_heightfield(
                    nextWorld, terrain.resolution, terrain.heights.data(),
                    ToRp(terrain.origin), ToRp(terrain.axisU), ToRp(terrain.axisV),
                    ToRp(terrain.axisHeight)) == RP_INVALID_BODY) {
                rp_world_destroy(nextWorld);
                return false;
            }
        }

        std::unordered_map<const DynamicBody*, rp_body_id> nextIds;
        std::unordered_map<const DynamicBody*, BackendSnapshot> nextSnapshots;
        nextIds.reserve(bodies.size());
        nextSnapshots.reserve(bodies.size());
        for (const DynamicBody* body : bodies) {
            rp_body_desc bodyDesc = rp_body_desc_default();
            bodyDesc.shape = body->sphere ? RP_BALL : body->wedge ? RP_WEDGE : RP_BOX;
            if (body->sphere) {
                const float diameter = DynamicBodySphereRadius(*body) * 2.0f;
                bodyDesc.size = { diameter, diameter, diameter };
            } else {
                bodyDesc.size = {
                    body->halfExtents.x * 2.0f,
                    body->halfExtents.y * 2.0f,
                    body->halfExtents.z * 2.0f
                };
            }
            bodyDesc.position = ToRp(body->position);
            bodyDesc.rotation = RotationQuaternion(body->rotation);
            bodyDesc.anchored = 0;
            bodyDesc.friction = body->friction;
            bodyDesc.elasticity = body->restitution;
            bodyDesc.gravity_scale = body->useGravity ? 1.0f : 0.0f;
            bodyDesc.density = body->mass / DynamicBodyVolume(*body);
            bodyDesc.user = const_cast<DynamicBody*>(body);
            const rp_body_id id = rp_body_create(nextWorld, &bodyDesc);
            if (id == RP_INVALID_BODY) {
                rp_world_destroy(nextWorld);
                return false;
            }
            rp_body_set_velocity(nextWorld, id, ToRp(body->velocity));
            rp_body_set_angular_velocity(nextWorld, id, ToRp(body->angularVelocity));
            nextIds.emplace(body, id);
            nextSnapshots.emplace(body, Capture(*body));
        }
        rp_world_destroy(backend_);
        backend_ = nextWorld;
        backendBodyIds_ = std::move(nextIds);
        backendSnapshots_ = std::move(nextSnapshots);
        backendWorld_ = &world;
        backendRevision_ = world.Revision();
        return true;
    }

    rp_world* backend_ = nullptr;
    const CollisionWorld* backendWorld_ = nullptr;
    uint64_t backendRevision_ = 0;
    std::unordered_map<const DynamicBody*, rp_body_id> backendBodyIds_;
    std::unordered_map<const DynamicBody*, BackendSnapshot> backendSnapshots_;

    std::vector<const Aabb*> candidates_;
    std::vector<Contact> contacts_;
};

} // namespace gbphysics
