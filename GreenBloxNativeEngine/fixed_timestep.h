#pragma once

#include <algorithm>
#include <cmath>
#include <cstddef>

namespace gbphysics {

class FixedStepAccumulator {
public:
    void AddFrameTime(float elapsed, float fixedStep, size_t maxSteps) {
        if (!std::isfinite(elapsed) || elapsed <= 0.0f ||
            !std::isfinite(fixedStep) || fixedStep <= 0.0f || maxSteps == 0) {
            return;
        }
        const float maximumAccumulatedTime = fixedStep * static_cast<float>(maxSteps);
        if (!std::isfinite(maximumAccumulatedTime)) return;
        accumulatedTime_ = std::min(
            accumulatedTime_ + elapsed, maximumAccumulatedTime);
    }

    bool HasStep(float fixedStep) const {
        return std::isfinite(fixedStep) && fixedStep > 0.0f &&
            accumulatedTime_ + kStepTolerance >= fixedStep;
    }

    void CompleteStep(float fixedStep) {
        if (!HasStep(fixedStep)) return;
        accumulatedTime_ = std::max(0.0f, accumulatedTime_ - fixedStep);
    }

    float Remainder() const {
        return accumulatedTime_;
    }

private:
    static constexpr float kStepTolerance = 1e-7f;
    float accumulatedTime_ = 0.0f;
};

} // namespace gbphysics
