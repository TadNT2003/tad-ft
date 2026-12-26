#pragma once

#include "tad/protocol/message.h"
#include "tad/common/byte_writer.h"
#include "tad/common/byte_reader.h"
#include "tad/common/helper.h"
#include <cstdint>
#include <cstddef>
#include <vector>
#include <tuple>
#include <optional>

namespace tad {
    class MessageCodec {
        public:
            template <typename T>
            std::vector<std::uint8_t> encode(const T& msg) const {
                static_assert(is_in_variant_v<T, Message>, "Must be one of the Message types");
                ByteWriter writer;
                std::apply([&](const auto&... fields) {
                    (write_field(writer, fields), ...);
                }, msg.fields());
                return writer.bytes();
            };

            template <typename T>
            [[nodiscard]] std::optional<T> decode(const std::vector<std::uint8_t>& payload) const {
                static_assert(is_in_variant_v<T, Message>, "Must be one of the Message types");
                ByteReader reader(payload.data(), payload.size());
                bool is_malformed = true;
                T msg;
                std::apply([&](auto&... fields) {
                    is_malformed = !(read_field(reader, fields) && ... && (reader.remaining() == 0));
                }, msg.fields());
                if (!is_malformed) return msg;
                return std::nullopt;
            };
    };
}
