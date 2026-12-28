#include "tad/common/byte_writer.h"
#include "tad/common/constants.h"
#include <type_traits>
#include <cstdint>
#include <cstddef>
#include <vector>
#include <string_view>
#include <stdexcept>

namespace tad {
    template <typename T>
    void ByteWriter::append_big_endian(T value) {
        static_assert(std::is_unsigned_v<T>, "use an unsigned integer type");
        for (int i = sizeof(T)-1; i >= 0; i--) {
            std::uint8_t byte = static_cast<std::uint8_t>((value >> (8*i)) & 0xFF);
            buffer_.push_back(byte);
        }
    }
    void ByteWriter::write_length(std::size_t size) {
        if (size <= MaxPayloadSize) {
            write_u32(static_cast<std::uint32_t>(size));
        }
        else throw std::length_error("Exceed maximum field limit of 1 MiB");
    }

    void ByteWriter::write_u8(std::uint8_t value) {
        append_big_endian(value);
    }
    void ByteWriter::write_u16(std::uint16_t value) {
        append_big_endian(value);
    }
    void ByteWriter::write_u24(std::uint32_t value) {
        if (value <= 0x00FFFFFF) {
            for (int i = sizeof(std::uint32_t)-2; i >= 0; i--) {
                std::uint8_t byte = static_cast<std::uint8_t>((value >> (8*i)) & 0xFF);
                buffer_.push_back(byte);
            }
        }
        else throw std::out_of_range("Value doesn't fit in 3 bytes");
    }
    void ByteWriter::write_u32(std::uint32_t value) {
        append_big_endian(value);
    }
    void ByteWriter::write_u64(std::uint64_t value) {
        append_big_endian(value);
    }
    void ByteWriter::write_bytes(const std::vector<std::uint8_t>& bytes) {
        std::size_t bytes_size = bytes.size();
        write_length(bytes_size);
        buffer_.insert(buffer_.end(), bytes.begin(), bytes.end());
    }
    void ByteWriter::write_string(std::string_view str) {
        std::size_t str_size = str.length();
        write_length(str_size);
        buffer_.insert(buffer_.end(), str.begin(), str.end());
    }
    void ByteWriter::write_raw(const std::vector<std::uint8_t>& bytes) {
        buffer_.insert(buffer_.end(), bytes.begin(), bytes.end());
    }
    // Kept for reference, not in use. To enable: move the definition to the header (templates
    // must be visible to callers), and check the element type, not just "constructible from
    // its own iterators".
    // template <typename T>
    // void ByteWriter::write_iterable(const T& values) {
    //     static_assert(tad::is_range_constructible<T>::value, "use an iterable object that could be range constructed");
    //     std::size_t size = std::size(values);
    //     write_length(size);
    //     buffer_.insert(buffer_.end(), values.begin(), values.end());
    // }

    const std::vector<std::uint8_t>& ByteWriter::bytes() const {return buffer_; }
    void ByteWriter::clear() { buffer_.clear(); }
}
