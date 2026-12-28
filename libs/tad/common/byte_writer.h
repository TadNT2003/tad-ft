#pragma once

#include <cstdint>
#include <cstddef>
#include <vector>
#include <string_view>

namespace tad {
    class ByteWriter {
        public:
            void write_u8(std::uint8_t value);
            void write_u16(std::uint16_t value);
            void write_u24(std::uint32_t value);
            void write_u32(std::uint32_t value);
            void write_u64(std::uint64_t value);
            void write_bytes(const std::vector<std::uint8_t>& bytes);
            void write_string(std::string_view str);
            void write_raw(const std::vector<std::uint8_t>& bytes);
            // template <typename T>
            // void write_iterable(const T& values);

            const std::vector<std::uint8_t>& bytes() const;
            void clear();

        private:
            template <typename T>
            void append_big_endian(T value);
            void write_length(std::size_t size);

            std::vector<std::uint8_t> buffer_;
    };
}