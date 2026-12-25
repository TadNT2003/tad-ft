#pragma once

#include <cstddef>

namespace tad {
    //Protocol
    inline constexpr std::size_t MaxPayloadSize = 1048576u;
    inline constexpr std::size_t FrameHeaderSize = 7u;
}
