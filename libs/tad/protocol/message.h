#pragma once

#include <cstdint>
#include <cstddef>
#include <string>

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

    struct BaseMessage {
        virtual const MessageType type() const = 0;
        virtual ~BaseMessage() = default;
    };
    struct HelloMessage : BaseMessage {
        std::uint16_t version;
        std::string name;
        std::string join_key;
        const MessageType type() const override { return MessageType::Hello; };
    };
    struct WelcomeMessage : BaseMessage {
        std::uint16_t version;
        std::uint16_t ping_interval_s;
        const MessageType type() const override { return MessageType::Welcome; };
    };
    struct StatusMessage : BaseMessage {
        std::uint16_t code;
        std::string message;
        const MessageType type() const override { return MessageType::Status; };
    };
    struct PingMessage : BaseMessage {
        const MessageType type() const override { return MessageType::Ping; };
    };
    struct PingAckMessage : BaseMessage {
        const MessageType type() const override { return MessageType::PingAck; };
    };
    struct GoodbyeMessage : BaseMessage {
        std::uint16_t code;
        std::string reason;
        const MessageType type() const override { return MessageType::Goodbye; };
    };
    struct IpcHelloMessage : BaseMessage {
        std::uint16_t version;
        std::string token;
        const MessageType type() const override { return MessageType::IpcHello; };
    };
    struct AgentInfoRequestMessage : BaseMessage {
        const MessageType type() const override { return MessageType::AgentInfoRequest; };
    };
    struct AgentInfoResponseMessage : BaseMessage {
        std::string server;
        std::string name;
        const MessageType type() const override { return MessageType::AgentInfoResponse; };
    };
}
