#pragma once

#include <optional>
#include <cstdint>
#include <cstddef>

namespace tad {
    // Reads big-endian values from bytes own by the caller
    // The bytes must outlive the reader and stay unchanged when in use.
    class ByteReader {
        public:
            ByteReader(const std::uint8_t* data, std::size_t size);

            [[nodiscard]] std::optional<std::uint8_t> read_u8();
            [[nodiscard]] std::optional<std::uint16_t> read_u16();
            [[nodiscard]] std::optional<std::uint32_t> read_u32();
            [[nodiscard]] std::optional<std::uint64_t> read_u64();

            std::size_t remaining() const;

        private:
            template <typename T>
            [[nodiscard]] std::optional<T> read_big_endian();

            const std::uint8_t* data_;
            std::size_t size_;
            std::size_t pos_ = 0;
    };
}
