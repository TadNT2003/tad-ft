#pragma once

#include "tad/protocol/message.h"
#include <cstdint>

namespace tad {
    enum class ConnectionType {
        AgentServer,        // Agent <-> Server
        LocalIPC,           // CLI <-> Agent
        RelayEnvelope       // Agent <-> Agent (relay envelope)
    };

    constexpr bool is_type_allowed(const ConnectionType conn_type, const std::uint8_t msg_type) {
        switch (conn_type) {
        case ConnectionType::AgentServer:
            return ((0x01 <= msg_type) && (msg_type <= 0x3F));
        case ConnectionType::LocalIPC:
            return (((0x01 <= msg_type) && (msg_type <= 0x0F)) || ((0x80 <= msg_type) && (msg_type <= 0xBF)));
        case ConnectionType::RelayEnvelope:
            return (((0x40 <= msg_type) && (msg_type <= 0x7F)) || (msg_type == static_cast<std::uint8_t>(MessageType::Status)));
        }
        return false;
    };
}
