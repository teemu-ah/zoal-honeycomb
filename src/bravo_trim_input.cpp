#include "bravo_trim_input.h"

#include "hid_manager.h"
#include "hidapi.h"

namespace zoal {

void HidTrimQueue::reset(HidTrimStatus status) {
    std::lock_guard<std::mutex> lock(mutex_);
    pending_ = HidTrimBatch{};
    pending_.status = status;
}

void HidTrimQueue::fail(const std::string& message) {
    std::lock_guard<std::mutex> lock(mutex_);
    pending_.count = 0;
    pending_.status = HidTrimStatus::Failed;
    pending_.error = message;
}

void HidTrimQueue::push(BravoTrimEvent event, TrimClock::time_point timestamp) {
    std::lock_guard<std::mutex> lock(mutex_);
    if (pending_.status != HidTrimStatus::Connected || event == BravoTrimEvent::None) return;
    if (event == BravoTrimEvent::InvalidReport) {
        ++pending_.invalid;
    } else if (event == BravoTrimEvent::Ambiguous) {
        ++pending_.ambiguous;
    } else if (pending_.count == pending_.events.size()) {
        ++pending_.overflow;
    } else {
        pending_.events[pending_.count++] = HidTrimEvent{event == BravoTrimEvent::Up, timestamp};
    }
}

HidTrimBatch HidTrimQueue::drain() {
    std::lock_guard<std::mutex> lock(mutex_);
    HidTrimBatch result = pending_;
    pending_.count = 0;
    pending_.overflow = 0;
    pending_.invalid = 0;
    pending_.ambiguous = 0;
    pending_.error.clear();
    return result;
}

BravoTrimInput::~BravoTrimInput() { stop(); }

void BravoTrimInput::start() {
    stop();
    queue_.reset(HidTrimStatus::Opening);
#ifdef __APPLE__
    stop_requested_.store(false);
    thread_ = std::thread(&BravoTrimInput::read_loop, this);
#else
    queue_.fail("Direct Bravo HID trim is not yet validated on this platform");
#endif
}

void BravoTrimInput::stop() {
    stop_requested_.store(true);
    if (thread_.joinable()) thread_.join();
    queue_.reset(HidTrimStatus::Idle);
}

HidTrimBatch BravoTrimInput::drain() { return queue_.drain(); }

void BravoTrimInput::read_loop() {
    std::string error;
    hid_device* device = OpenBravo(error);
    if (!device) {
        queue_.fail("Could not open Bravo HID input; check its connection and input permissions: " + error);
        return;
    }
    queue_.reset(HidTrimStatus::Connected);
    BravoTrimDecoder decoder;
    std::array<std::uint8_t, 256> report{};
    while (!stop_requested_.load()) {
        const int length = hid_read_timeout(device, report.data(), report.size(), 100);
        if (length < 0) {
            queue_.fail("Bravo HID input read failed or device disconnected");
            break;
        }
        if (length == 0) continue;
        const BravoTrimEvent event = decoder.decode(report.data(), static_cast<std::size_t>(length));
        if (event != BravoTrimEvent::None) queue_.push(event, TrimClock::now());
    }
    hid_close(device);
}

}  // namespace zoal
