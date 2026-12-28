#pragma once

#include <optional>
#include <cstdint>
#include <cstddef>
#include <vector>
#include <string>

namespace tad {
    // Reads big-endian values from bytes owned by the caller
    // The bytes must outlive the reader and stay unchanged when in use.
    class ByteReader {
        public:
            ByteReader(const std::uint8_t* data, std::size_t size);

            [[nodiscard]] std::optional<std::uint8_t> read_u8();
            [[nodiscard]] std::optional<std::uint16_t> read_u16();
            [[nodiscard]] std::optional<std::uint32_t> read_u24();
            [[nodiscard]] std::optional<std::uint32_t> read_u32();
            [[nodiscard]] std::optional<std::uint64_t> read_u64();
            [[nodiscard]] std::optional<std::vector<std::uint8_t>> read_bytes();
            [[nodiscard]] std::optional<std::string> read_string();
            // template <typename T>
            // [[nodiscard]] std::optional<T> read_iterable();

            std::size_t remaining() const;

        private:
            template <typename T>
            [[nodiscard]] std::optional<T> read_big_endian();
            [[nodiscard]] std::optional<std::uint32_t> read_length();

            const std::uint8_t* data_;
            std::size_t size_;
            std::size_t pos_ = 0;
    };
}
