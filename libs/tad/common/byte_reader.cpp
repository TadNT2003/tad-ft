#include "tad/common/byte_reader.h"
// #include "tad/common/types.h"
#include <optional>
#include <cstdint>
#include <cstddef>
#include <type_traits>
#include <vector>
#include <string>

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
    std::optional<std::uint32_t> ByteReader::read_length() {
        std::size_t start_pos = pos_;
        std::optional<std::uint32_t> length = read_u32();
        if ((!length.has_value()) || (*length > remaining())) {
            pos_ = start_pos;
            return std::nullopt;
        }
        return length;
    }

    ByteReader::ByteReader(const std::uint8_t* data, std::size_t size)
        : data_(data), size_(size) {}
    std::optional<std::uint8_t> ByteReader::read_u8() {
        return read_big_endian<std::uint8_t>();
    }
    std::optional<std::uint16_t> ByteReader::read_u16() {
        return read_big_endian<std::uint16_t>();
    }
    std::optional<std::uint32_t> ByteReader::read_u24() {
        std::size_t start_pos = pos_;
        auto u16_read = this->read_u16();
        auto u8_read = this->read_u8();
        if (u16_read.has_value() && u8_read.has_value()) {
            std::uint16_t u16_byte = *u16_read;
            std::uint8_t u8_byte = *u8_read;
            return (static_cast<std::uint32_t>(u16_byte) << 8) | static_cast<std::uint32_t>(u8_byte);
        }
        pos_ = start_pos;
        return std::nullopt;
    }
    std::optional<std::uint32_t> ByteReader::read_u32() {
        return read_big_endian<std::uint32_t>();
    }
    std::optional<std::uint64_t> ByteReader::read_u64() {
        return read_big_endian<std::uint64_t>();
    }
    std::optional<std::vector<std::uint8_t>> ByteReader::read_bytes() {
        std::optional<std::uint32_t> length = read_length();
        if (length.has_value()) {
            std::vector<std::uint8_t> bytes(data_ + pos_, data_ + pos_ + *length);
            pos_ += *length;
            return bytes;
        }
        return std::nullopt;
    }
    std::optional<std::string> ByteReader::read_string() {
        std::optional<std::uint32_t> length = read_length();
        if (length.has_value()) {
            std::string str(data_ + pos_, data_ + pos_ + *length);
            pos_ += *length;
            return str;
        }
        return std::nullopt;
    }
    // Kept for reference, not in use. To enable: move the definition to the header (templates
    // must be visible to callers), and check the element type, not just "constructible from
    // its own iterators".
    // template <typename T>
    // std::optional<T> ByteReader::read_iterable() {
    //     static_assert(tad::is_range_constructible<T>::value, "use an iterable object that could be range constructed");
    //     std::optional<std::uint32_t> length_t = read_length();
    //     if (length_t.has_value()) {
    //         std::size_t length = static_cast<std::size_t>(length_t.value());
    //         T res(data_ + pos_, data_ + pos_ + length);
    //         pos_ += length;
    //         return res;
    //     }
    //     return std::nullopt;
    // }

    std::size_t ByteReader::remaining() const {
        return size_ - pos_;
    }
}
