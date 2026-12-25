#pragma once

#include "tad/protocol/message.h"
#include <cstdint>
#include <cstddef>
#include <memory>
#include <vector>

namespace tad {
    class MessageProcesser {
        public:
            const std::vector<std::uint8_t>& encode(const BaseMessage& msg) const;
            [[nodiscard]] std::unique_ptr<BaseMessage> decode(const std::uint8_t type, const std::vector<std::uint8_t>& payload) const;
    };
}
