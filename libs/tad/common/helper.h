#pragma once

#include "tad/common/byte_writer.h"
#include "tad/common/byte_reader.h"
#include <type_traits>
#include <cstdint>
#include <cstddef>
#include <vector>
#include <string>
#include <variant>

namespace tad {
    template <typename T, typename Variant>
    struct is_in_variant : std::false_type {};

    template <typename T, typename... Ts>
    struct is_in_variant<T, std::variant<Ts...>>:
        std::bool_constant<(std::is_same_v<T, Ts> || ...)> {};

    template <typename T, typename Variant>
    inline constexpr bool is_in_variant_v = is_in_variant<T, Variant>::value;

    void write_field(ByteWriter& writer, std::uint8_t value);
    void write_field(ByteWriter& writer, std::uint16_t value);
    void write_field(ByteWriter& writer, std::uint32_t value);
    void write_field(ByteWriter& writer, std::uint64_t value);
    void write_field(ByteWriter& writer, const std::string& value);
    void write_field(ByteWriter& writer, const std::vector<std::uint8_t>& value);
}
