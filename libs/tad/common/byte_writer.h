#pragma once

#include <cstdint>
#include <vector>

namespace tad {
    class ByteWriter {
        public:
            void write_u8(std::uint8_t value);
            void write_u16(std::uint16_t value);
            void write_u32(std::uint32_t value);
            void write_u64(std::uint64_t value);

            const std::vector<std::uint8_t>& bytes() const;
            void clear();

        private:
            std::vector<std::uint8_t> buffer_;
    };
}