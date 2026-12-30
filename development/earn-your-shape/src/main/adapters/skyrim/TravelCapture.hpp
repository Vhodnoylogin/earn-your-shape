#pragma once

#include "common/Validation.hpp"
#include <algorithm>
#include <optional>

namespace lp {
// One arrival per departure. A clock jump or a position change alone is
// insufficient. SE/AE supplies hours, VR supplies a marked position transfer.
class TravelCapture {
public:
    struct Journey {
        double days{};
        bool onFoot{};
    };

    void observe(double day, bool mounted) noexcept {
        if (!pending_ && !marked_) {
            start_ = day;
            onFoot_ = !mounted;
        }
    }
    void positionStart(bool fastTravel, bool mounted) noexcept {
        if (pending_ || !start_) return;
        onFoot_ &= !mounted;
        marked_ = fastTravel;
    }
    void positionEnd() noexcept {
        if (marked_ && !pending_) pending_ = true;
        marked_ = false;
    }
    void nativeEnd(double hours) noexcept {
        if (!start_ || pending_ || !std::isfinite(hours) || hours <= 0) return;
        reportedDays_ = hours / 24.0;
        pending_ = true;
    }
    bool pending() const noexcept { return pending_; }
    double departure() const noexcept { return start_.value_or(0.0); }
    std::optional<Journey> arrival(double day, double tail, bool mounted) const noexcept {
        if (!pending_ || !start_ || !detail::validDay(day) || !detail::validDay(tail)) return {};
        // Never rewrite elapsed time already charged to an earlier event.
        const double gap = day - std::max(*start_, tail);
        if (gap <= 0) return {};
        return Journey{std::min(gap, reportedDays_.value_or(gap)), onFoot_ && !mounted};
    }
private:
    std::optional<double> start_, reportedDays_;
    bool onFoot_{}, marked_{}, pending_{};
};
} // namespace lp
