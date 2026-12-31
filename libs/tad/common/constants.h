#pragma once

#include <cstdint>
#include <cstddef>

namespace tad {
    // Maximum size of payload - 1MiB
    inline constexpr std::size_t MaxPayloadSize = 1048576u;
    // Maximum size of frame queue - 4MiB
    inline constexpr std::size_t MaxFrameQueueSize = 4194304u;
    // Size of frame header size - 7 bytes
    inline constexpr std::size_t FrameHeaderSize = 7u;
    // TadFT protocol signature - TADF
    inline constexpr std::uint32_t ProtocolSignatureCode = 0x54414446u;
}
