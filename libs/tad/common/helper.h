#pragma once

#include "tad/common/byte_writer.h"
#include "tad/common/byte_reader.h"
#include <type_traits>
#include <cstdint>
#include <cstddef>
#include <vector>
#include <string>
#include <variant>
#include <optional>

namespace tad {
    template <typename T, typename Variant>
    struct is_in_variant : std::false_type {};

    template <typename T, typename... Ts>
    struct is_in_variant<T, std::variant<Ts...>>:
        std::bool_constant<(std::is_same_v<T, Ts> || ...)> {};

    template <typename T, typename Variant>
    inline constexpr bool is_in_variant_v = is_in_variant<T, Variant>::value;

    // Universal ByteWrite
    void write_field(ByteWriter& writer, std::uint8_t value);
    void write_field(ByteWriter& writer, std::uint16_t value);
    void write_field(ByteWriter& writer, std::uint32_t value);
    void write_field(ByteWriter& writer, std::uint64_t value);
    void write_field(ByteWriter& writer, const std::string& value);
    void write_field(ByteWriter& writer, const std::vector<std::uint8_t>& value);

    // Universal ByteRead
    bool read_field(ByteReader& reader, std::uint8_t& value);
    bool read_field(ByteReader& reader, std::uint16_t& value);
    bool read_field(ByteReader& reader, std::uint32_t& value);
    bool read_field(ByteReader& reader, std::uint64_t& value);
    bool read_field(ByteReader& reader, std::string& value);
    bool read_field(ByteReader& reader, std::vector<std::uint8_t>& value);
}
