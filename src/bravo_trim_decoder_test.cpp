#include "bravo_trim_decoder.h"

#include <array>
#include <cassert>
#include <cstdio>

int main() {
    using zoal::BravoTrimDecoder;
    using zoal::BravoTrimEvent;
    BravoTrimDecoder decoder;
    std::array<std::uint8_t, 18> report{};
    report[14] = 0x82;
    assert(decoder.decode(report.data(), report.size()) == BravoTrimEvent::None);
    report[14] = 0xc2;
    assert(decoder.decode(report.data(), report.size()) == BravoTrimEvent::Up);
    assert(decoder.decode(report.data(), report.size()) == BravoTrimEvent::None);
    report[14] = 0x82;
    assert(decoder.decode(report.data(), report.size()) == BravoTrimEvent::None);
    report[14] = 0xa2;
    assert(decoder.decode(report.data(), report.size()) == BravoTrimEvent::Down);
    assert(decoder.decode(report.data(), 17) == BravoTrimEvent::InvalidReport);
    assert(decoder.decode(nullptr, 18) == BravoTrimEvent::InvalidReport);
    report[14] = 0x82;
    assert(decoder.decode(report.data(), report.size()) == BravoTrimEvent::None);
    report[14] = 0xe2;
    assert(decoder.decode(report.data(), report.size()) == BravoTrimEvent::Ambiguous);
    decoder.reset();
    assert(decoder.decode(report.data(), report.size()) == BravoTrimEvent::None);
    report[14] = 0x82;
    assert(decoder.decode(report.data(), report.size()) == BravoTrimEvent::None);
    report[14] = 0xc2;
    assert(decoder.decode(report.data(), report.size()) == BravoTrimEvent::Up);

    decoder.reset();
    report[14] = 0x82;
    assert(decoder.decode(report.data(), report.size()) == BravoTrimEvent::None);
    int up_count = 0;
    int down_count = 0;
    for (int i = 0; i < 72; ++i) {
        report[14] = i < 48 ? 0xc2 : 0xa2;
        const auto event = decoder.decode(report.data(), report.size());
        up_count += event == BravoTrimEvent::Up;
        down_count += event == BravoTrimEvent::Down;
        report[14] = 0x82;
        assert(decoder.decode(report.data(), report.size()) == BravoTrimEvent::None);
    }
    assert(up_count == 48 && down_count == 24);
    std::puts("bravo_trim_decoder_test: OK");
}
