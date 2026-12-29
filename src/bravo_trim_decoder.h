#pragma once

#include <cstddef>
#include <cstdint>

namespace zoal {

enum class BravoTrimEvent { None, Up, Down, Ambiguous, InvalidReport };

// Decodes the 18-byte input reports observed from the Bravo on macOS.
class BravoTrimDecoder {
public:
    BravoTrimEvent decode(const std::uint8_t* report, std::size_t length);
    void reset();

private:
    bool initialized_ = false;
    std::uint8_t previous_ = 0;
};

}  // namespace zoal
