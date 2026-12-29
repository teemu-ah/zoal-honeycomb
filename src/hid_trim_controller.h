#pragma once

#include <chrono>
#include <functional>

#include "bravo_trim_input.h"
#include "commands.h"
#include "trim_hold.h"

namespace zoal {

class HidTrimController {
public:
    HidTrimController(Logger& logger, TrimInput& input, const CommandHooks& commands,
                      const DatarefAccessors& accessors,
                      std::function<TrimClock::time_point()> now = TrimClock::now);
    ~HidTrimController();

    void tick(const TrimWheels* trim);
    void reset();

private:
    bool configure(const TrimWheels& trim);
    void end_hold();

    Logger& logger_;
    TrimInput& input_;
    CommandHooks commands_;
    DatarefAccessors accessors_;
    std::function<TrimClock::time_point()> now_;
    bool configured_ = false;
    bool usable_ = false;
    bool dataref_mode_ = false;
    DirectTrimRuntime direct_;
    void* up_command_ = nullptr;
    void* down_command_ = nullptr;
    void* held_command_ = nullptr;
    NormalizedTrimHolds holds_{std::chrono::milliseconds(50), std::chrono::milliseconds(50),
                               std::chrono::milliseconds(200), false, false};
    TrimClock::time_point deadline_{};
};

}  // namespace zoal
