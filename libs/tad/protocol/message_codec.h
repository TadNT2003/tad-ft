#pragma once

#include "tad/protocol/message.h"
#include <cstdint>
#include <cstddef>
#include <memory>
#include <vector>

namespace tad {
    class MessageCodec {
        public:
            template <typename T>
            const std::vector<std::uint8_t> encode(const T& msg) const;

            template <typename T>
            [[nodiscard]] std::unique_ptr<T> decode(const std::uint8_t type, const std::vector<std::uint8_t>& payload) const;
    };
}
