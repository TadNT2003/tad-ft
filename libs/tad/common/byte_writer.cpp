#include "tad/common/byte_writer.h"
#include <cstdint>
#include <vector>

namespace tad {
    void ByteWriter::write_u8(std::uint8_t value) {
        buffer_.push_back(value);
    }
    void ByteWriter::write_u16(std::uint16_t value) {
        for (int i = sizeof(std::uint16_t)-1; i >= 0; i--) {
            std::uint8_t byte = static_cast<std::uint8_t>((value >> (8*i)) & 0xFF);
            buffer_.push_back(byte);
        }
    }
    const std::vector<std::uint8_t>& ByteWriter::bytes() const {return buffer_; }
    void ByteWriter::clear() { buffer_.clear(); }
}
