#pragma once

#include <algorithm>
#include <cmath>

namespace gbanimation {

inline float FrameIndependentBlend(
    float delta,
    float blendAtReferenceFrame,
    float referenceFramesPerSecond = 60.0f) {
    if (!std::isfinite(delta) || !std::isfinite(blendAtReferenceFrame) ||
        !std::isfinite(referenceFramesPerSecond) || delta <= 0.0f ||
        referenceFramesPerSecond <= 0.0f) return 0.0f;
    const float frameBlend = std::clamp(blendAtReferenceFrame, 0.0f, 1.0f);
    return 1.0f - std::pow(
        1.0f - frameBlend, delta * referenceFramesPerSecond);
}

}
