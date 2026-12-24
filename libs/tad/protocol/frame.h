#pragma once

#include <cstdint>
#include <vector>

namespace tad {
    struct Frame {
        std::uint8_t type = 0;
        std::uint8_t flags = 0;
        std::uint16_t request_id = 0;
        std::vector<std::uint8_t> payload;
    };
}