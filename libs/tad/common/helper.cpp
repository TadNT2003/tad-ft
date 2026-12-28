#include "tad/common/helper.h"
#include "tad/common/byte_writer.h"
#include "tad/common/byte_reader.h"
#include <type_traits>
#include <cstdint>
#include <cstddef>
#include <vector>
#include <string>
#include <optional>

namespace tad {
    void write_field(ByteWriter& writer, std::uint8_t value) {
        writer.write_u8(value);
    }
    void write_field(ByteWriter& writer, std::uint16_t value) {
        writer.write_u16(value);
    }
    void write_field(ByteWriter& writer, std::uint32_t value) {
        writer.write_u32(value);
    }
    void write_field(ByteWriter& writer, std::uint64_t value) {
        writer.write_u64(value);
    }
    void write_field(ByteWriter& writer, const std::string& value) {
        writer.write_string(value);
    }
    void write_field(ByteWriter& writer, const std::vector<std::uint8_t>& value) {
        writer.write_bytes(value);
    }

    bool read_field(ByteReader& reader, std::uint8_t& value) {
        const auto& read_val = reader.read_u8();
        if (read_val.has_value()) {
            value = *read_val;
            return true;
        }
        return false;
    }
    bool read_field(ByteReader& reader, std::uint16_t& value) {
        const auto& read_val = reader.read_u16();
        if (read_val.has_value()) {
            value = *read_val;
            return true;
        }
        return false;
    }
    bool read_field(ByteReader& reader, std::uint32_t& value) {
        const auto& read_val = reader.read_u32();
        if (read_val.has_value()) {
            value = *read_val;
            return true;
        }
        return false;
    }
    bool read_field(ByteReader& reader, std::uint64_t& value) {
        const auto& read_val = reader.read_u64();
        if (read_val.has_value()) {
            value = *read_val;
            return true;
        }
        return false;
    }
    bool read_field(ByteReader& reader, std::string& value) {
        const auto& read_val = reader.read_string();
        if (read_val.has_value()) {
            value = *read_val;
            return true;
        }
        return false;
    }
    bool read_field(ByteReader& reader, std::vector<std::uint8_t>& value) {
        const auto& read_val = reader.read_bytes();
        if (read_val.has_value()) {
            value = *read_val;
            return true;
        }
        return false;
    }
}