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
        std::uint16_t version = 0;
        std::string name;
        std::string join_key;
        static constexpr MessageType type = MessageType::Hello;
        auto fields()
            { return std::tie(version, name, join_key); };
        auto fields() const
            { return std::tie(version, name, join_key); };
    };
    struct WelcomeMessage {
        std::uint16_t version = 0;
        std::uint16_t ping_interval_s = 0;
        static constexpr MessageType type = MessageType::Welcome;
        auto fields()
            { return std::tie(version, ping_interval_s); };
        auto fields() const
            { return std::tie(version, ping_interval_s); };
    };
    struct StatusMessage {
        std::uint16_t code = 0;
        std::string message;
        static constexpr MessageType type = MessageType::Status;
        auto fields()
            { return std::tie(code, message); };
        auto fields() const
            { return std::tie(code, message); };
    };
    struct PingMessage {
        static constexpr MessageType type = MessageType::Ping;
        auto fields() { return std::tie(); };
        auto fields() const { return std::tie(); };
    };
    struct PingAckMessage {
        static constexpr MessageType type = MessageType::PingAck;
        auto fields()
            { return std::tie(); };
        auto fields() const
            { return std::tie(); };
    };
    struct GoodbyeMessage {
        std::uint16_t code = 0;
        std::string reason;
        static constexpr MessageType type = MessageType::Goodbye;
        auto fields()
            { return std::tie(code, reason); };
        auto fields() const
            { return std::tie(code, reason); };
    };
    struct IpcHelloMessage {
        std::uint16_t version = 0;
        std::string token;
        static constexpr MessageType type = MessageType::IpcHello;
        auto fields()
            { return std::tie(version, token); };
        auto fields() const
            { return std::tie(version, token); };
    };
    struct AgentInfoRequestMessage {
        static constexpr MessageType type = MessageType::AgentInfoRequest;
        auto fields() { return std::tie(); };
        auto fields() const { return std::tie(); };
    };
    struct AgentInfoResponseMessage {
        std::uint8_t state = 0;
        std::string server;
        std::string name;
        std::uint16_t last_reject_code = 0;
        std::string last_reject_message;
        static constexpr MessageType type = MessageType::AgentInfoResponse;
        auto fields()
            { return std::tie(state, server, name, last_reject_code, last_reject_message); };
        auto fields() const
            { return std::tie(state, server, name, last_reject_code, last_reject_message); };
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
