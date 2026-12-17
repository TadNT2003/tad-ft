#include "tad/common/byte_writer.h"
#include <type_traits>
#include <cstdint>
#include <vector>

namespace {
    template <typename T>
    void append_big_endian(std::vector<std::uint8_t>& buffer, T value) {
        static_assert(std::is_unsigned_v<T>, "use an unsigned integer type");
        for (int i = sizeof(T)-1; i >= 0; i--) {
            std::uint8_t byte = static_cast<std::uint8_t>((value >> (8*i)) & 0xFF);
            buffer.push_back(byte);
        }
    }
}

namespace tad {
    void ByteWriter::write_u8(std::uint8_t value) {
        append_big_endian(buffer_, value);
    }
    void ByteWriter::write_u16(std::uint16_t value) {
        append_big_endian(buffer_, value);
    }
    void ByteWriter::write_u32(std::uint32_t value) {
        append_big_endian(buffer_, value);
    }
    void ByteWriter::write_u64(std::uint64_t value) {
        append_big_endian(buffer_, value);
    }
    const std::vector<std::uint8_t>& ByteWriter::bytes() const {return buffer_; }
    void ByteWriter::clear() { buffer_.clear(); }
}
