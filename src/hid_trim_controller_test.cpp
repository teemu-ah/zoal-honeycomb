#include "hid_trim_controller.h"
#include "test_logger.h"

#include <cassert>
#include <chrono>
#include <cstdio>
#include <string>
#include <vector>

namespace {

using namespace std::chrono_literals;

struct FakeInput : zoal::TrimInput {
    zoal::HidTrimQueue queue;
    int starts = 0;
    int stops = 0;
    void start() override { ++starts; queue.reset(zoal::HidTrimStatus::Connected); }
    void stop() override { ++stops; queue.reset(zoal::HidTrimStatus::Idle); }
    zoal::HidTrimBatch drain() override { return queue.drain(); }
    void push(bool up) {
        queue.push(up ? zoal::BravoTrimEvent::Up : zoal::BravoTrimEvent::Down, zoal::TrimClock::now());
    }
};

bool contains(const std::vector<std::string>& logs, const std::string& value) {
    for (const auto& line : logs) if (line.find(value) != std::string::npos) return true;
    return false;
}

void test_queue_order_overflow_and_failure() {
    zoal::HidTrimQueue queue;
    queue.reset(zoal::HidTrimStatus::Connected);
    auto timestamp = zoal::TrimClock::now();
    for (int i = 0; i < 260; ++i) {
        queue.push(i % 2 ? zoal::BravoTrimEvent::Down : zoal::BravoTrimEvent::Up, timestamp + i * 1ms);
    }
    queue.push(zoal::BravoTrimEvent::InvalidReport, timestamp);
    queue.push(zoal::BravoTrimEvent::Ambiguous, timestamp);
    auto batch = queue.drain();
    assert(batch.count == 256 && batch.overflow == 4 && batch.invalid == 1 && batch.ambiguous == 1);
    for (std::size_t i = 0; i < batch.count; ++i) {
        assert(batch.events[i].up == (i % 2 == 0));
        assert(batch.events[i].timestamp == timestamp + i * 1ms);
    }
    assert(queue.drain().count == 0 && queue.drain().overflow == 0);
    queue.push(zoal::BravoTrimEvent::Up, timestamp);
    queue.fail("disconnected");
    queue.push(zoal::BravoTrimEvent::Down, timestamp);
    batch = queue.drain();
    assert(batch.status == zoal::HidTrimStatus::Failed && batch.count == 0 && batch.error == "disconnected");
    queue.reset(zoal::HidTrimStatus::Connected);
    assert(queue.drain().count == 0);
}

void test_dataref_order_and_reset() {
    zoal_test::CapturingLogger logger;
    FakeInput input;
    float value = 1.0f;
    int writes = 0;
    zoal::DatarefAccessors access;
    access.get_float = [&](void*) { return value; };
    access.set_float = [&](void*, double next) { value = static_cast<float>(next); ++writes; };
    zoal::HidTrimController controller(logger, input, {}, access);
    zoal::TrimWheels trim;
    trim.source = "hid";
    trim.mode = "dataref";
    trim.direct_runtime = zoal::DirectTrimRuntime{&value, -1.0f, 1.0f, 0.25f, 0.25f};
    controller.tick(&trim);
    input.push(true);
    input.push(false);
    controller.tick(&trim);
    assert(value == 0.75f && writes == 2);
    input.push(true);
    controller.reset();
    controller.tick(&trim);
    controller.tick(&trim);
    assert(value == 0.75f && writes == 2 && input.starts == 2 && input.stops == 1);
    controller.tick(nullptr);
    assert(input.stops == 2);
}

void test_holds_cap_reversal_disconnect_and_reset() {
    zoal_test::CapturingLogger logger;
    FakeInput input;
    int up = 0, down = 0;
    std::vector<std::string> calls;
    zoal::CommandHooks commands;
    commands.find_command = [&](const std::string& name) -> void* {
        return name == "up" ? &up : name == "down" ? &down : nullptr;
    };
    commands.command_begin = [&](void* command) { calls.push_back(command == &up ? "begin up" : "begin down"); };
    commands.command_end = [&](void* command) { calls.push_back(command == &up ? "end up" : "end down"); };
    zoal::TrimClock::time_point now{};
    zoal::HidTrimController controller(logger, input, commands, {}, [&] { return now; });
    zoal::TrimWheels trim;
    trim.source = "hid";
    trim.mode = "command_hold";
    trim.up_cmd = "up";
    trim.down_cmd = "down";
    controller.tick(&trim);
    for (int i = 0; i < 5; ++i) input.push(true);
    controller.tick(&trim);
    assert((calls == std::vector<std::string>{"begin up"}));
    assert(contains(logger.snapshot(), "hold-time cap"));
    now += 199ms;
    controller.tick(&trim);
    assert(calls.size() == 1);
    now += 1ms;
    controller.tick(&trim);
    assert((calls == std::vector<std::string>{"begin up", "end up"}));
    input.push(true);
    input.push(false);
    controller.tick(&trim);
    assert((calls == std::vector<std::string>{"begin up", "end up", "begin up", "end up", "begin down"}));
    assert(contains(logger.snapshot(), "interrupted by reversal"));
    input.queue.fail("disconnected");
    controller.tick(&trim);
    assert(calls.back() == "end down");
    assert(contains(logger.snapshot(), "disconnected"));
    controller.reset();
    assert(input.stops == 1);
    controller.tick(&trim);
    input.push(true);
    controller.tick(&trim);
    controller.reset();
    assert(calls.back() == "end up" && input.stops == 2);
}

void test_invalid_configuration_does_not_start_input() {
    zoal_test::CapturingLogger logger;
    FakeInput input;
    zoal::HidTrimController controller(logger, input, {}, {});
    zoal::TrimWheels trim;
    trim.source = "hid";
    trim.mode = "dataref";
    controller.tick(&trim);
    controller.tick(&trim);
    assert(input.starts == 0 && contains(logger.snapshot(), "not configured"));
    controller.reset();
}

void test_normalized_command_holds() {
    zoal_test::CapturingLogger logger;
    FakeInput input;
    int up = 0, down = 0;
    std::vector<std::string> calls;
    zoal::CommandHooks commands;
    commands.find_command = [&](const std::string& name) -> void* {
        return name == "up" ? &up : name == "down" ? &down : nullptr;
    };
    commands.command_begin = [&](void* command) { calls.push_back(command == &up ? "begin up" : "begin down"); };
    commands.command_end = [&](void* command) { calls.push_back(command == &up ? "end up" : "end down"); };
    zoal::TrimClock::time_point now{};
    zoal::HidTrimController controller(logger, input, commands, {}, [&] { return now; });
    zoal::TrimWheels trim;
    trim.source = "hid";
    trim.mode = "command_hold";
    trim.up_cmd = "up";
    trim.down_cmd = "down";
    trim.detents_per_rotation_up = 48;
    trim.detents_per_rotation_down = 24;
    trim.hold_cap_ms = 2000;
    controller.tick(&trim);

    for (int i = 0; i < 48; ++i) input.push(true);
    controller.tick(&trim);
    now += 1199ms;
    controller.tick(&trim);
    assert((calls == std::vector<std::string>{"begin up"}));
    now += 1ms;
    controller.tick(&trim);
    assert(calls.back() == "end up");

    for (int i = 0; i < 24; ++i) input.push(false);
    controller.tick(&trim);
    now += 1199ms;
    controller.tick(&trim);
    assert(calls.back() == "begin down");
    now += 1ms;
    controller.tick(&trim);
    assert(calls.back() == "end down");

    controller.reset();
    trim.detents_per_rotation_up = 32;
    trim.detents_per_rotation_down = 1;
    trim.hold_cap_ms = 200;
    controller.tick(&trim);
    input.push(true);
    controller.tick(&trim);
    now += 37499us;
    controller.tick(&trim);
    assert(calls.back() == "begin up");
    now += 1us;
    controller.tick(&trim);
    assert(calls.back() == "end up");
    input.push(false);
    controller.tick(&trim);
    assert(contains(logger.snapshot(), "hold-time cap"));
    now += 200ms;
    controller.tick(&trim);
    assert(calls.back() == "end down");
}

}  // namespace

int main() {
    test_queue_order_overflow_and_failure();
    test_dataref_order_and_reset();
    test_holds_cap_reversal_disconnect_and_reset();
    test_invalid_configuration_does_not_start_input();
    test_normalized_command_holds();
    std::puts("hid_trim_controller_test: OK");
}
