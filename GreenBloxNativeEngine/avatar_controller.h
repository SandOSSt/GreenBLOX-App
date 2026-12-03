#pragma once

#include "animation_math.h"
#include "avatar_definition.h"
#include "game_physics.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <deque>

namespace gbavatar {

static_assert(kR6Definition.collisionRadius == gbphysics::PlayerController::HalfWidth());
static_assert(kR6Definition.collisionHalfHeight == gbphysics::PlayerController::HalfHeight());

struct SeatSurface {
    gbphysics::Vec3 topCenter{};
    float halfWidth = 0.0f;
    float halfDepth = 0.0f;
    float facing = 0.0f;
};

inline bool IsAtSeat(
    const gbphysics::Vec3& playerPosition,
    const SeatSurface& seat,
    float verticalTolerance = 0.12f) {
    if (!std::isfinite(verticalTolerance) || verticalTolerance < 0.0f ||
        !std::isfinite(seat.topCenter.x) || !std::isfinite(seat.topCenter.y) ||
        !std::isfinite(seat.topCenter.z) || !std::isfinite(seat.halfWidth) ||
        !std::isfinite(seat.halfDepth) || !std::isfinite(seat.facing) ||
        seat.halfWidth <= 0.0f || seat.halfDepth <= 0.0f) {
        return false;
    }

    const float dx = playerPosition.x - seat.topCenter.x;
    const float dz = playerPosition.z - seat.topCenter.z;
    const float cosine = std::cos(seat.facing);
    const float sine = std::sin(seat.facing);
    const float localX = dx * cosine - dz * sine;
    const float localZ = dx * sine + dz * cosine;
    const float feetY = playerPosition.y - gbphysics::PlayerController::HalfHeight();
    return std::abs(feetY - seat.topCenter.y) <= verticalTolerance &&
        std::abs(localX) <= seat.halfWidth &&
        std::abs(localZ) <= seat.halfDepth;
}

inline bool IsSeatContact(
    const gbphysics::Vec3& playerPosition,
    bool grounded,
    const SeatSurface& seat) {
    return grounded && IsAtSeat(playerPosition, seat);
}

inline gbphysics::Vec3 SeatRootPosition(const SeatSurface& seat) {
    const float forwardOffset = std::min(0.2f, std::max(0.0f, seat.halfDepth * 0.5f));
    return {
        seat.topCenter.x + std::sin(seat.facing) * forwardOffset,
        seat.topCenter.y + gbphysics::PlayerController::HalfHeight(),
        seat.topCenter.z + std::cos(seat.facing) * forwardOffset
    };
}

inline constexpr std::array<float, 4> kSittingPose{
    -1.57079632679f, -1.57079632679f, -0.55f, -0.55f
};
inline constexpr float kSittingRenderOffsetY = 0.54f;

class AvatarController : public gbphysics::PlayerController {
public:
    void Reset(gbphysics::Vec3 spawnPosition) {
        gbphysics::PlayerController::Reset(spawnPosition);
        walkPhase_ = 0.0f;
        limbRotations_.fill(0.0f);
        sitting_ = false;
    }

    void SetSitting(bool sitting) {
        sitting_ = sitting;
    }

    bool IsSitting() const {
        return sitting_;
    }

    void UpdateAvatarAnimation(float delta) {
        if (!std::isfinite(delta) || delta <= 0.0f) return;
        const float speed = std::hypot(velocity.x, velocity.z) / 16.0f;
        if (!std::isfinite(speed)) return;
        if (sitting_) {
            const float blend = gbanimation::FrameIndependentBlend(delta, 0.12f);
            for (size_t index = 0; index < limbRotations_.size(); ++index) {
                limbRotations_[index] +=
                    (kSittingPose[index] - limbRotations_[index]) * blend;
            }
            return;
        }
        if (speed > 0.05f && grounded) {
            walkPhase_ += delta * 9.0f * std::min(1.0f, speed + 0.4f);
            const float swing = std::sin(walkPhase_) * 0.6f * std::min(1.0f, speed);
            limbRotations_ = { swing, -swing, -swing, swing };
            return;
        }

        const std::array<float, 4> pose = grounded
            ? std::array<float, 4>{ 0.0f, 0.0f, 0.0f, 0.0f }
            : std::array<float, 4>{ -0.3f, 0.3f, -0.8f, -0.8f };
        const float blend = gbanimation::FrameIndependentBlend(
            delta, grounded ? 0.15f : 0.2f);
        for (size_t index = 0; index < limbRotations_.size(); ++index) {
            limbRotations_[index] += (pose[index] - limbRotations_[index]) * blend;
        }
    }

    const std::array<float, 4>& LimbRotations() const {
        return limbRotations_;
    }

private:
    float walkPhase_ = 0.0f;
    std::array<float, 4> limbRotations_{};
    bool sitting_ = false;
};

class RemoteAvatarAnimator {
public:
    struct Transform {
        float x = 0.0f;
        float y = 0.0f;
        float z = 0.0f;
        float facing = 0.0f;
    };

    void PushSnapshot(float x, float y, float z, float facing, bool grounded) {
        if (!std::isfinite(x) || !std::isfinite(y) ||
            !std::isfinite(z) || !std::isfinite(facing)) {
            return;
        }

        const Transform incoming{ x, y, z, facing };
        if (!hasPosition_) {
            transform_ = incoming;
            previousX_ = x;
            previousY_ = y;
            previousZ_ = z;
            lastSnapshotTime_ = clock_;
            lastMovementTime_ = clock_;
            hasPosition_ = true;
            samples_.push_back({ clock_, incoming, grounded });
            grounded_ = grounded;
            return;
        }

        const double sampleInterval = clock_ - lastSnapshotTime_;
        const float dx = x - previousX_;
        const float dy = y - previousY_;
        const float dz = z - previousZ_;
        const float distance = std::hypot(dx, dz);
        const float worldDistanceSquared =
            dx * dx + dy * dy + dz * dz;
        const bool teleport = !std::isfinite(worldDistanceSquared) ||
            worldDistanceSquared >= kTeleportDistance * kTeleportDistance ||
            sampleInterval > kMaximumSampleAge;

        if (sampleInterval > 0.0 && sampleInterval <= kMaximumSampleAge) {
            const double deviation = std::abs(sampleInterval - sampleIntervalEma_);
            sampleIntervalEma_ += (sampleInterval - sampleIntervalEma_) * kTimingEma;
            jitterEma_ += (deviation - jitterEma_) * kTimingEma;
            interpolationDelay_ = std::clamp(
                sampleIntervalEma_ * 2.0 + jitterEma_ * 2.0,
                kMinimumInterpolationDelay,
                kMaximumInterpolationDelay);
        }

        if (teleport) {
            samples_.clear();
            transform_ = incoming;
            walkSpeed_ = 0.0f;
            lastMovementTime_ = clock_;
        } else if (distance > kMovementThreshold) {
            const double duration = std::max(sampleInterval, kMinimumSampleInterval);
            walkSpeed_ = duration <= kMaximumSampleAge
                ? std::clamp(static_cast<float>(distance / duration / 16.0), 0.0f, 1.0f)
                : 0.0f;
            lastMovementTime_ = clock_;
        }

        previousX_ = x;
        previousY_ = y;
        previousZ_ = z;
        lastSnapshotTime_ = clock_;
        grounded_ = grounded;
        samples_.push_back({ clock_, incoming, grounded });
        while (samples_.size() > kMaximumBufferedSnapshots) samples_.pop_front();
    }

    std::array<float, 4> Update(float delta) {
        if (!std::isfinite(delta) || delta <= 0.0f) return limbRotations_;
        clock_ += delta;
        if (!samples_.empty()) {
            const Snapshot sample = SampleAt(clock_ - interpolationDelay_);
            SmoothTransform(sample.transform, delta);
            grounded_ = sample.grounded;
        }

        if (sitting_) {
            const float blend = gbanimation::FrameIndependentBlend(delta, 0.12f);
            for (size_t index = 0; index < limbRotations_.size(); ++index) {
                limbRotations_[index] +=
                    (kSittingPose[index] - limbRotations_[index]) * blend;
            }
            return limbRotations_;
        }

        if (clock_ - lastMovementTime_ > kMovementTimeout) walkSpeed_ = 0.0f;
        if (walkSpeed_ > 0.05f && grounded_) {
            walkPhase_ += delta * 9.0f * std::min(1.0f, walkSpeed_ + 0.4f);
            const float swing = std::sin(walkPhase_) * 0.6f * std::min(1.0f, walkSpeed_);
            limbRotations_ = { swing, -swing, -swing, swing };
            return limbRotations_;
        }

        const std::array<float, 4> pose = grounded_
            ? std::array<float, 4>{ 0.0f, 0.0f, 0.0f, 0.0f }
            : std::array<float, 4>{ -0.3f, 0.3f, -0.8f, -0.8f };
        const float blend = gbanimation::FrameIndependentBlend(
            delta, grounded_ ? 0.15f : 0.2f);
        for (size_t index = 0; index < limbRotations_.size(); ++index) {
            limbRotations_[index] += (pose[index] - limbRotations_[index]) * blend;
        }
        return limbRotations_;
    }

    const std::array<float, 4>& LimbRotations() const {
        return limbRotations_;
    }

    const Transform& RenderTransform() const {
        return transform_;
    }

    double InterpolationDelay() const {
        return interpolationDelay_;
    }

    void SetSitting(bool sitting) {
        sitting_ = sitting;
    }

    bool IsSitting() const {
        return sitting_;
    }

    bool Grounded() const {
        return grounded_;
    }

private:
    struct Snapshot {
        double time = 0.0;
        Transform transform;
        bool grounded = false;
    };

    static constexpr float kMovementThreshold = 0.025f;
    static constexpr float kMovementTimeout = 0.25f;
    static constexpr float kMaximumSampleAge = 1.0f;
    static constexpr float kPositionSmoothingSeconds = 0.06f;
    static constexpr float kTeleportDistance = 16.0f;
    static constexpr float kTwoPi = 6.28318530717958647692f;
    static constexpr double kMinimumSampleInterval = 1.0 / 60.0;
    static constexpr double kMinimumInterpolationDelay = 0.06;
    static constexpr double kMaximumInterpolationDelay = 0.2;
    static constexpr double kTimingEma = 0.1;
    static constexpr size_t kMaximumBufferedSnapshots = 16;

    Snapshot SampleAt(double time) const {
        if (time <= samples_.front().time) return samples_.front();
        for (size_t index = 1; index < samples_.size(); ++index) {
            const Snapshot& previous = samples_[index - 1];
            const Snapshot& next = samples_[index];
            if (time > next.time) continue;

            const double duration = next.time - previous.time;
            const float blend = duration > 0.0
                ? static_cast<float>((time - previous.time) / duration)
                : 1.0f;
            const float facingDelta = std::remainder(
                next.transform.facing - previous.transform.facing, kTwoPi);
            return {
                time,
                {
                    previous.transform.x +
                        (next.transform.x - previous.transform.x) * blend,
                    previous.transform.y +
                        (next.transform.y - previous.transform.y) * blend,
                    previous.transform.z +
                        (next.transform.z - previous.transform.z) * blend,
                    std::remainder(
                        previous.transform.facing + facingDelta * blend, kTwoPi)
                },
                blend < 0.5f ? previous.grounded : next.grounded
            };
        }
        return samples_.back();
    }

    void SmoothTransform(const Transform& target, float delta) {
        const float dx = target.x - transform_.x;
        const float dy = target.y - transform_.y;
        const float dz = target.z - transform_.z;
        const float distanceSquared = dx * dx + dy * dy + dz * dz;
        if (!std::isfinite(distanceSquared) ||
            distanceSquared >= kTeleportDistance * kTeleportDistance) {
            transform_ = target;
            return;
        }

        const float blend = 1.0f - std::exp(-delta / kPositionSmoothingSeconds);
        transform_.x += dx * blend;
        transform_.y += dy * blend;
        transform_.z += dz * blend;
        transform_.facing = std::remainder(
            transform_.facing +
                std::remainder(target.facing - transform_.facing, kTwoPi) * blend,
            kTwoPi);
    }

    std::deque<Snapshot> samples_;
    float previousX_ = 0.0f;
    float previousY_ = 0.0f;
    float previousZ_ = 0.0f;
    float walkSpeed_ = 0.0f;
    float walkPhase_ = 0.0f;
    std::array<float, 4> limbRotations_{};
    Transform transform_{};
    double clock_ = 0.0;
    double lastSnapshotTime_ = 0.0;
    double lastMovementTime_ = 0.0;
    double sampleIntervalEma_ = 0.05;
    double jitterEma_ = 0.0;
    double interpolationDelay_ = 0.1;
    bool grounded_ = false;
    bool hasPosition_ = false;
    bool sitting_ = false;
};

} // namespace gbavatar
