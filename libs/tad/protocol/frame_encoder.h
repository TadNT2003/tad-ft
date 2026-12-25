#pragma once

#include "tad/protocol/frame.h"
#include <cstdint>
#include <cstddef>
#include <vector>

namespace tad {
    class FrameEncoder {
        public:
            [[nodiscard]] std::vector<std::uint8_t> encode(const Frame& frame) const;
    };
}
