#include "tad/protocol/message.h"
#include "tad/protocol/message_processer.h"
#include "tad/common/byte_writer.h"
#include "tad/common/byte_reader.h"
#include <cstdint>
#include <cstddef>
#include <memory>
#include <vector>

namespace tad {
    const std::vector<std::uint8_t>& MessageProcesser::encode(const BaseMessage& msg) const {
        ByteWriter writer;
        switch (msg.type()) {
        case MessageType::Hello:
            const HelloMessage& hello = static_cast<const HelloMessage&>(msg);
            writer.write_u16(hello.version);
            writer.write_string(hello.name);
            writer.write_string(hello.join_key);
            break;
        case MessageType::Welcome:
            const WelcomeMessage& welcome = static_cast<const WelcomeMessage&>(msg);
            writer.write_u16(welcome.version);
            writer.write_u16(welcome.ping_interval_s);
            break;
        case MessageType::Status:
            const StatusMessage& status = static_cast<const StatusMessage&>(msg);
            writer.write_u16(status.code);
            writer.write_string(status.message);
            break;
        case MessageType::Goodbye:
            const GoodbyeMessage& goodbye = static_cast<const GoodbyeMessage&>(msg);
            writer.write_u16(goodbye.code);
            writer.write_string(goodbye.reason);
            break;
        case MessageType::IpcHello:
            const IpcHelloMessage& IpcHello = static_cast<const IpcHelloMessage&>(msg);
            writer.write_u16(IpcHello.version);
            writer.write_string(IpcHello.token);
            break;

        default:
            break;
        }
        return writer.bytes();
    };
    std::unique_ptr<BaseMessage> MessageProcesser::decode(const std::uint8_t type, const std::vector<std::uint8_t>& payload) const {
        ByteReader reader(payload.data(), payload.size());
        switch (static_cast<MessageType>(type)) {
        case MessageType::Hello: {
            const auto& version = reader.read_u16();
            const auto& name = reader.read_string();
            const auto& join_key = reader.read_string();
            if (version && name && join_key && (reader.remaining() == 0)) {
                auto msg_ptr = std::make_unique<HelloMessage>();
                msg_ptr->version = *version;
                msg_ptr->name = *name;
                msg_ptr->join_key = *join_key;
                return msg_ptr;
            }
            break;
        }
        case MessageType::Welcome: {
            const auto& version = reader.read_u16();
            const auto& ping_interval_s = reader.read_u16();
            if (version && ping_interval_s && (reader.remaining() == 0)) {
                auto msg_ptr = std::make_unique<WelcomeMessage>();
                msg_ptr->version = *version;
                msg_ptr->ping_interval_s = *ping_interval_s;
                return msg_ptr;
            }
            break;
        }
        case MessageType::Status: {
            const auto& code = reader.read_u16();
            const auto& message = reader.read_string();
            if (code && message && (reader.remaining() == 0)) {
                auto msg_ptr = std::make_unique<StatusMessage>();
                msg_ptr->code = *code;
                msg_ptr->message = *message;
                return msg_ptr;
            }
            break;
        }
        case MessageType::Goodbye: {
            const auto& code = reader.read_u16();
            const auto& reason = reader.read_string();
            if (code && reason && (reader.remaining() == 0)) {
                auto msg_ptr = std::make_unique<GoodbyeMessage>();
                msg_ptr->code = *code;
                msg_ptr->reason = *reason;
                return msg_ptr;
            }
            break;
        }
        case MessageType::IpcHello: {
            const auto& version = reader.read_u16();
            const auto& token = reader.read_string();
            if (version && token && (reader.remaining() == 0)) {
                auto msg_ptr = std::make_unique<IpcHelloMessage>();
                msg_ptr->version = *version;
                msg_ptr->token = *token;
                return msg_ptr;
            }
            break;
        }

        default:
            break;
        }
        return nullptr;
    };
}
