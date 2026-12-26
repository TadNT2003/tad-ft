#include "tad/protocol/message.h"
#include "tad/protocol/message_codec.h"
#include "tad/common/byte_writer.h"
#include "tad/common/byte_reader.h"
#include "tad/common/helper.h"
#include <cstdint>
#include <cstddef>
#include <memory>
#include <vector>
#include <tuple>

namespace tad {
    template <typename T>
    const std::vector<std::uint8_t> MessageCodec::encode(const T& msg) const {
        static_assert(is_in_variant_v<T, Message>, "Must be one of the Message types");
        ByteWriter writer;
        std::apply([&](const auto&... fields) { (write_field(writer, fields), ...); }, msg.fields() );
        return writer.bytes();
    };

    template <typename T>
    std::unique_ptr<T> MessageCodec::decode(const std::uint8_t type, const std::vector<std::uint8_t>& payload) const {
        ByteReader reader(payload.data(), payload.size());
        // switch (static_cast<MessageType>(type)) {
        // case MessageType::Hello: {
        //     const auto& version = reader.read_u16();
        //     const auto& name = reader.read_string();
        //     const auto& join_key = reader.read_string();
        //     if (version && name && join_key && (reader.remaining() == 0)) {
        //         auto msg_ptr = std::make_unique<HelloMessage>();
        //         msg_ptr->version = *version;
        //         msg_ptr->name = *name;
        //         msg_ptr->join_key = *join_key;
        //         return msg_ptr;
        //     }
        //     break;
        // }
        // case MessageType::Welcome: {
        //     const auto& version = reader.read_u16();
        //     const auto& ping_interval_s = reader.read_u16();
        //     if (version && ping_interval_s && (reader.remaining() == 0)) {
        //         auto msg_ptr = std::make_unique<WelcomeMessage>();
        //         msg_ptr->version = *version;
        //         msg_ptr->ping_interval_s = *ping_interval_s;
        //         return msg_ptr;
        //     }
        //     break;
        // }
        // case MessageType::Status: {
        //     const auto& code = reader.read_u16();
        //     const auto& message = reader.read_string();
        //     if (code && message && (reader.remaining() == 0)) {
        //         auto msg_ptr = std::make_unique<StatusMessage>();
        //         msg_ptr->code = *code;
        //         msg_ptr->message = *message;
        //         return msg_ptr;
        //     }
        //     break;
        // }
        // case MessageType::Goodbye: {
        //     const auto& code = reader.read_u16();
        //     const auto& reason = reader.read_string();
        //     if (code && reason && (reader.remaining() == 0)) {
        //         auto msg_ptr = std::make_unique<GoodbyeMessage>();
        //         msg_ptr->code = *code;
        //         msg_ptr->reason = *reason;
        //         return msg_ptr;
        //     }
        //     break;
        // }
        // case MessageType::IpcHello: {
        //     const auto& version = reader.read_u16();
        //     const auto& token = reader.read_string();
        //     if (version && token && (reader.remaining() == 0)) {
        //         auto msg_ptr = std::make_unique<IpcHelloMessage>();
        //         msg_ptr->version = *version;
        //         msg_ptr->token = *token;
        //         return msg_ptr;
        //     }
        //     break;
        // }

        // default:
        //     break;
        // }
        // return nullptr;
    };
}
