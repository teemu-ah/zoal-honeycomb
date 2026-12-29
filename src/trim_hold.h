#pragma once

#include <algorithm>
#include <chrono>
#include <cmath>
#include <optional>

#include "types.h"

namespace zoal {

struct NormalizedTrimHolds {
    std::chrono::steady_clock::duration up;
    std::chrono::steady_clock::duration down;
    std::chrono::milliseconds cap;
    bool up_exceeds_cap;
    bool down_exceeds_cap;
};

inline std::optional<NormalizedTrimHolds> normalized_trim_holds(const TrimWheels& trim) {
    const int hold = trim.hold_ms.value_or(50);
    const int cap = trim.hold_cap_ms.value_or(200);
    const double up_count = trim.detents_per_rotation_up.value_or(24.0f);
    const double down_count = trim.detents_per_rotation_down.value_or(24.0f);
    if (hold <= 0 || cap <= 0 || hold > cap || cap > 60000 ||
        !std::isfinite(up_count) || up_count <= 0 ||
        !std::isfinite(down_count) || down_count <= 0) return std::nullopt;

    const double up_ms = static_cast<double>(hold) * 24.0 / up_count;
    const double down_ms = static_cast<double>(hold) * 24.0 / down_count;
    using Duration = std::chrono::steady_clock::duration;
    using FractionalMilliseconds = std::chrono::duration<double, std::milli>;
    const auto up = std::chrono::duration_cast<Duration>(FractionalMilliseconds(std::min(up_ms, static_cast<double>(cap))));
    const auto down = std::chrono::duration_cast<Duration>(FractionalMilliseconds(std::min(down_ms, static_cast<double>(cap))));
    if (up <= Duration::zero() || down <= Duration::zero()) return std::nullopt;
    return NormalizedTrimHolds{up, down, std::chrono::milliseconds(cap), up_ms > cap, down_ms > cap};
}

}  // namespace zoal
