#include "tad/common/helper.h"
#include "tad/common/byte_writer.h"
#include "tad/common/byte_reader.h"
#include <type_traits>
#include <cstdint>
#include <cstddef>
#include <vector>
#include <string>

namespace tad {
    // template <typename T>
    // void write_field(ByteWriter writer, T value) {
    //     if constexpr (std::is_unsigned_v<T>) {
    //         switch (sizeof(value))
    //         {
    //         case 1:
    //             writer.write_u8(value);
    //             break;
    //         case 2:
    //             writer.write_u16(value);
    //             break;
    //         case 4:
    //             writer.write_u32(value);
    //             break;
    //         case 8:
    //             writer.write_u64(value);
    //             break;

    //         default:
    //             break;
    //         }
    //     }
    //     if constexpr (std::is_same_v<std::decay_t<T>, std::string>) {
    //         writer.write_string(value);
    //     }
    //     if constexpr (std::is_same_v<std::decay_t<T>, std::vector<std::uint8_t>>) {
    //         writer.write_bytes(value);
    //     }
    // }
    void write_field(ByteWriter& writer, std::uint8_t value) {
        writer.write_u8(value);
    };
    void write_field(ByteWriter& writer, std::uint16_t value) {
        writer.write_u16(value);
    };
    void write_field(ByteWriter& writer, std::uint32_t value) {
        writer.write_u32(value);
    };
    void write_field(ByteWriter& writer, std::uint64_t value) {
        writer.write_u64(value);
    };
    void write_field(ByteWriter& writer, const std::string& value) {
        writer.write_string(value);
    };
    void write_field(ByteWriter& writer, const std::vector<std::uint8_t>& value) {
        writer.write_bytes(value);
    };
}