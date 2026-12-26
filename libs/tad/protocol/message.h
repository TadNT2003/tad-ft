#pragma once

#include <cstdint>
#include <cstddef>
#include <string>
#include <variant>
#include <tuple>

namespace tad {
    enum class MessageType : std::uint8_t {
        Hello = 0x01,
        Welcome = 0x02,
        Status = 0x03,
        Ping = 0x04,
        PingAck = 0x05,
        Goodbye = 0x06,
        IpcHello = 0x80,
        AgentInfoRequest = 0x81,
        AgentInfoResponse = 0x82,
    };

    struct HelloMessage {
        std::uint16_t version;
        std::string name;
        std::string join_key;
        static constexpr MessageType type = MessageType::Hello;
        auto fields() { return std::tie(version, name, join_key); };
    };
    struct WelcomeMessage {
        std::uint16_t version;
        std::uint16_t ping_interval_s;
        static constexpr MessageType type = MessageType::Welcome;
        auto fields() { return std::tie(version, ping_interval_s); };
    };
    struct StatusMessage {
        std::uint16_t code;
        std::string message;
        static constexpr MessageType type = MessageType::Status;
        auto fields() { return std::tie(code, message); };
    };
    struct PingMessage {
        static constexpr MessageType type = MessageType::Ping;
        auto fields() { return std::tie(); };
    };
    struct PingAckMessage {
        static constexpr MessageType type = MessageType::PingAck;
        auto fields() { return std::tie(); };
    };
    struct GoodbyeMessage {
        std::uint16_t code;
        std::string reason;
        static constexpr MessageType type = MessageType::Goodbye;
        auto fields() { return std::tie(code, reason); };
    };
    struct IpcHelloMessage {
        std::uint16_t version;
        std::string token;
        static constexpr MessageType type = MessageType::IpcHello;
        auto fields() { return std::tie(version, token); };
    };
    struct AgentInfoRequestMessage {
        static constexpr MessageType type = MessageType::AgentInfoRequest;
        auto fields() { return std::tie(); };
    };
    struct AgentInfoResponseMessage {
        std::string server;
        std::string name;
        static constexpr MessageType type = MessageType::AgentInfoResponse;
        auto fields() { return std::tie(server, name); };
    };

    using Message = std::variant<
        HelloMessage,
        WelcomeMessage,
        StatusMessage,
        PingMessage,
        PingAckMessage,
        GoodbyeMessage,
        IpcHelloMessage,
        AgentInfoRequestMessage,
        AgentInfoResponseMessage
    >;
}
