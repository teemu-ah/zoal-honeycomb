#include "bravo_trim_decoder.h"

namespace zoal {

BravoTrimEvent BravoTrimDecoder::decode(const std::uint8_t* report, std::size_t length) {
    if (!report || length != 18) return BravoTrimEvent::InvalidReport;

    constexpr std::uint8_t up = 0x40;
    constexpr std::uint8_t down = 0x20;
    const std::uint8_t current = report[14] & (up | down);
    if (!initialized_) {
        previous_ = current;
        initialized_ = true;
        return BravoTrimEvent::None;
    }

    const std::uint8_t rising = current & static_cast<std::uint8_t>(~previous_);
    previous_ = current;
    if (rising == (up | down)) return BravoTrimEvent::Ambiguous;
    if (rising == up) return BravoTrimEvent::Up;
    if (rising == down) return BravoTrimEvent::Down;
    return BravoTrimEvent::None;
}

void BravoTrimDecoder::reset() {
    initialized_ = false;
    previous_ = 0;
}

}  // namespace zoal
