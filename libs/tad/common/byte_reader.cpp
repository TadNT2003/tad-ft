#include "tad/common/byte_reader.h"
#include <optional>
#include <cstdint>
#include <cstddef>
#include <type_traits>

namespace tad {
    template <typename T>
    std::optional<T> ByteReader::read_big_endian() {
        static_assert(std::is_unsigned_v<T>, "use an unsigned integer type");
        if ((size_ - pos_) < sizeof(T)) return std::nullopt;
        T readByte = static_cast<T>(0x00);
        for (std::size_t i = 0; i < sizeof(T); i++) {
            readByte = static_cast<T>((readByte << 8) | data_[pos_+i]);
        }
        pos_ += sizeof(T);
        return readByte;
    }

    ByteReader::ByteReader(const std::uint8_t* data, std::size_t size)
        : data_(data), size_(size) {}
    std::optional<std::uint8_t> ByteReader::read_u8() {
        return read_big_endian<std::uint8_t>();
    }
    std::optional<std::uint16_t> ByteReader::read_u16() {
        return read_big_endian<std::uint16_t>();
    }
    std::optional<std::uint32_t> ByteReader::read_u32() {
        return read_big_endian<std::uint32_t>();
    }
    std::optional<std::uint64_t> ByteReader::read_u64() {
        return read_big_endian<std::uint64_t>();
    }

    std::size_t ByteReader::remaining() const {
        return size_ - pos_;
    }
}
