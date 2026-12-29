#include "hid_trim_controller.h"

#include <algorithm>
#include <utility>

namespace zoal {
namespace {
constexpr const char* k_up_command = "sim/flight_controls/pitch_trim_up_mech";
constexpr const char* k_down_command = "sim/flight_controls/pitch_trim_down_mech";
}

HidTrimController::HidTrimController(Logger& logger, TrimInput& input, const CommandHooks& commands,
                                     const DatarefAccessors& accessors,
                                     std::function<TrimClock::time_point()> now)
    : logger_(logger), input_(input), commands_(commands), accessors_(accessors), now_(std::move(now)) {}

HidTrimController::~HidTrimController() { reset(); }

bool HidTrimController::configure(const TrimWheels& trim) {
    dataref_mode_ = trim.mode == "dataref";
    if (dataref_mode_) {
        if (!trim.direct_runtime || !accessors_.get_float || !accessors_.set_float) {
            logger_.Error("HID trim: direct dataref is not configured");
            return false;
        }
        direct_ = *trim.direct_runtime;
    } else if (trim.mode == "command_hold") {
        if (!commands_.find_command || !commands_.command_begin || !commands_.command_end) {
            logger_.Error("HID trim: command hooks are unavailable");
            return false;
        }
        const std::string& up = trim.up_cmd.empty() ? std::string(k_up_command) : trim.up_cmd;
        const std::string& down = trim.down_cmd.empty() ? std::string(k_down_command) : trim.down_cmd;
        up_command_ = commands_.find_command(up);
        down_command_ = commands_.find_command(down);
        if (!up_command_ || !down_command_ || up_command_ == down_command_) {
            logger_.Errorf("HID trim: command pair is missing or identical: %s / %s", up.c_str(), down.c_str());
            return false;
        }
        const auto holds = normalized_trim_holds(trim);
        if (!holds) {
            logger_.Error("HID trim: invalid command hold duration, cap, or detent counts");
            return false;
        }
        holds_ = *holds;
    } else {
        logger_.Error("HID trim: select direct dataref or command hold output");
        return false;
    }
    logger_.Warning("HID trim enabled: unbind the Bravo trim buttons in X-Plane to avoid duplicate inputs");
    input_.start();
    return true;
}

void HidTrimController::end_hold() {
    if (held_command_) {
        commands_.command_end(held_command_);
        held_command_ = nullptr;
    }
}

void HidTrimController::reset() {
    end_hold();
    if (configured_ && usable_) input_.stop();
    configured_ = false;
    usable_ = false;
}

void HidTrimController::tick(const TrimWheels* trim) {
    if (!trim || trim->source != "hid") {
        if (configured_) reset();
        return;
    }
    if (!configured_) {
        configured_ = true;
        usable_ = configure(*trim);
    }
    if (!usable_) return;

    const HidTrimBatch batch = input_.drain();
    if (!batch.error.empty()) logger_.Errorf("HID trim: %s", batch.error.c_str());
    if (batch.overflow)
        logger_.Errorf("HID trim: %llu input events dropped due to queue overflow",
                       static_cast<unsigned long long>(batch.overflow));
    if (batch.invalid || batch.ambiguous)
        logger_.Errorf("HID trim: %llu invalid reports and %llu ambiguous transitions",
                       static_cast<unsigned long long>(batch.invalid),
                       static_cast<unsigned long long>(batch.ambiguous));
    if (batch.status != HidTrimStatus::Connected) {
        end_hold();
        return;
    }

    const auto now = now_();
    if (held_command_ && now >= deadline_) end_hold();
    std::size_t capped = 0;
    std::size_t interrupted = 0;
    for (std::size_t i = 0; i < batch.count; ++i) {
        if (dataref_mode_) {
            const float current = static_cast<float>(accessors_.get_float(direct_.dataref));
            const float delta = batch.events[i].up ? direct_.up_delta : -direct_.down_delta;
            accessors_.set_float(direct_.dataref, std::clamp(current + delta, direct_.min_trim, direct_.max_trim));
            continue;
        }

        void* command = batch.events[i].up ? up_command_ : down_command_;
        if (held_command_ && held_command_ != command) {
            if (deadline_ > now) ++interrupted;
            end_hold();
        }
        if (!held_command_) {
            commands_.command_begin(command);
            held_command_ = command;
            deadline_ = now;
        }
        const auto limit = now + holds_.cap;
        const auto duration = batch.events[i].up ? holds_.up : holds_.down;
        const bool exceeds_cap = batch.events[i].up ? holds_.up_exceeds_cap : holds_.down_exceeds_cap;
        if (exceeds_cap || duration > limit - deadline_) ++capped;
        deadline_ += std::min(duration, limit - deadline_);
    }
    if (capped)
        logger_.Warningf("HID trim: %zu command pulses exceeded the hold-time cap", capped);
    if (interrupted)
        logger_.Warningf("HID trim: %zu pending command holds interrupted by reversal", interrupted);
}

}  // namespace zoal
