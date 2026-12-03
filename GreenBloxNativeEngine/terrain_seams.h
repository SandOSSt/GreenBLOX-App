#pragma once

#include "game_physics.h"

#include <cmath>
#include <cstdint>
#include <map>
#include <optional>
#include <tuple>

namespace gbterrain {

class SeamNormals {
public:
    void Add(gbphysics::Vec3 position, gbphysics::Vec3 normal) {
        const auto key = MakeKey(position);
        if (!key || !std::isfinite(normal.x) || !std::isfinite(normal.y) ||
            !std::isfinite(normal.z)) return;
        gbphysics::Vec3& sum = sums_[*key];
        sum.x += normal.x;
        sum.y += normal.y;
        sum.z += normal.z;
    }

    std::optional<gbphysics::Vec3> FindNormalized(gbphysics::Vec3 position) const {
        const auto key = MakeKey(position);
        if (!key) return std::nullopt;
        const auto found = sums_.find(*key);
        if (found == sums_.end()) return std::nullopt;
        const gbphysics::Vec3& sum = found->second;
        const float lengthSquared = sum.x * sum.x + sum.y * sum.y + sum.z * sum.z;
        if (!std::isfinite(lengthSquared) || lengthSquared <= 1e-12f) return std::nullopt;
        const float inverseLength = 1.0f / std::sqrt(lengthSquared);
        return gbphysics::Vec3{
            sum.x * inverseLength, sum.y * inverseLength, sum.z * inverseLength
        };
    }

private:
    using Key = std::tuple<int64_t, int64_t, int64_t>;

    static std::optional<Key> MakeKey(gbphysics::Vec3 position) {
        const auto quantize = [](float value) -> std::optional<int64_t> {
            if (!std::isfinite(value)) return std::nullopt;
            constexpr double scale = 10000.0;
            constexpr double int64Limit = 9223372036854775808.0;
            const double scaled = std::round(static_cast<double>(value) * scale);
            if (scaled < -int64Limit || scaled >= int64Limit) {
                return std::nullopt;
            }
            return static_cast<int64_t>(scaled);
        };
        const auto x = quantize(position.x);
        const auto y = quantize(position.y);
        const auto z = quantize(position.z);
        if (!x || !y || !z) return std::nullopt;
        return Key{ *x, *y, *z };
    }

    std::map<Key, gbphysics::Vec3> sums_;
};

}
