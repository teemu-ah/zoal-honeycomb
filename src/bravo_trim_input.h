#pragma once

#include <array>
#include <atomic>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <mutex>
#include <string>
#include <thread>

#include "bravo_trim_decoder.h"

namespace zoal {

using TrimClock = std::chrono::steady_clock;

struct HidTrimEvent {
    bool up = false;
    TrimClock::time_point timestamp{};
};

enum class HidTrimStatus { Idle, Opening, Connected, Failed };

struct HidTrimBatch {
    std::array<HidTrimEvent, 256> events{};
    std::size_t count = 0;
    std::uint64_t overflow = 0;
    std::uint64_t invalid = 0;
    std::uint64_t ambiguous = 0;
    HidTrimStatus status = HidTrimStatus::Idle;
    std::string error;
};

class HidTrimQueue {
public:
    void reset(HidTrimStatus status);
    void fail(const std::string& message);
    void push(BravoTrimEvent event, TrimClock::time_point timestamp);
    HidTrimBatch drain();

private:
    std::mutex mutex_;
    HidTrimBatch pending_;
};

class TrimInput {
public:
    virtual ~TrimInput() = default;
    virtual void start() = 0;
    virtual void stop() = 0;
    virtual HidTrimBatch drain() = 0;
};

class BravoTrimInput : public TrimInput {
public:
    ~BravoTrimInput() override;
    void start() override;
    void stop() override;
    HidTrimBatch drain() override;

private:
    void read_loop();

    std::atomic<bool> stop_requested_{false};
    std::thread thread_;
    HidTrimQueue queue_;
};

}  // namespace zoal
