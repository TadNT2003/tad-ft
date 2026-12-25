#include "tad/protocol/frame.h"
#include "tad/protocol/frame_encoder.h"
#include "tad/common/byte_writer.h"
#include "tad/common/constants.h"
#include <cstdint>
#include <cstddef>
#include <vector>
#include <stdexcept>

namespace tad {
    std::vector<std::uint8_t> FrameEncoder::encode(const Frame& frame) const {
        ByteWriter byte_writer;
        std::size_t length = frame.payload.size();
        if (length > MaxPayloadSize) throw std::length_error("Exceed maximum payload limit");
        byte_writer.write_u24(static_cast<std::uint32_t>(length));
        byte_writer.write_u8(frame.type);
        byte_writer.write_u8(frame.flags);
        byte_writer.write_u16(frame.request_id);
        byte_writer.write_raw(frame.payload);
        return byte_writer.bytes();
    }
}
