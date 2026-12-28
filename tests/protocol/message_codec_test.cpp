#include "tad/protocol/message_codec.h"
#include "tad/protocol/message.h"
#include "tad/common/constants.h"
#include <gtest/gtest.h>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <stdexcept>
#include <string>
#include <vector>

namespace {
    using Bytes = std::vector<std::uint8_t>;

    // Checks one message against bytes written by hand from PROTOCOL.md 7.6:
    // - encoding gives exactly these bytes
    // - decoding them gives the same field values back
    // - every shorter payload, and one with an extra byte, is rejected
    template <typename T>
    void expect_codec(const T& message, const Bytes& expected) {
        tad::MessageCodec codec;
        EXPECT_EQ(codec.encode(message), expected);

        const std::optional<T> decoded = codec.decode<T>(expected);
        ASSERT_TRUE(decoded.has_value());
        EXPECT_TRUE(decoded->fields() == message.fields());

        for (std::size_t size = 0; size < expected.size(); size++) {
            const Bytes cut(expected.begin(), expected.begin() + static_cast<std::ptrdiff_t>(size));
            EXPECT_FALSE(codec.decode<T>(cut).has_value()) << "cut to " << size << " bytes";
        }

        Bytes extra = expected;
        extra.push_back(0x00);
        EXPECT_FALSE(codec.decode<T>(extra).has_value()) << "with an extra byte";
    }
}

// --- one test per message: exact bytes, round trip, cut off, extra byte

TEST(MessageCodec, Hello) {
    tad::HelloMessage message;
    message.version = 1;
    message.name = "MAC";
    message.join_key = "k";
    expect_codec(message, {
        0x00, 0x01,
        0x00, 0x00, 0x00, 0x03, 0x4D, 0x41, 0x43,
        0x00, 0x00, 0x00, 0x01, 0x6B
    });
}

TEST(MessageCodec, Welcome) {
    tad::WelcomeMessage message;
    message.version = 0x0102;
    message.ping_interval_s = 0x0304;
    expect_codec(message, {0x01, 0x02, 0x03, 0x04});
}

TEST(MessageCodec, Status) {
    tad::StatusMessage message;
    message.code = 300;
    message.message = "no";
    expect_codec(message, {
        0x01, 0x2C,
        0x00, 0x00, 0x00, 0x02, 0x6E, 0x6F
    });
}

TEST(MessageCodec, Ping) {
    expect_codec(tad::PingMessage{}, {});
}

TEST(MessageCodec, PingAck) {
    expect_codec(tad::PingAckMessage{}, {});
}

TEST(MessageCodec, Goodbye) {
    tad::GoodbyeMessage message;
    message.code = 6;
    message.reason = "bye";
    expect_codec(message, {
        0x00, 0x06,
        0x00, 0x00, 0x00, 0x03, 0x62, 0x79, 0x65
    });
}

TEST(MessageCodec, IpcHello) {
    tad::IpcHelloMessage message;
    message.version = 1;
    message.token = "t0";
    expect_codec(message, {
        0x00, 0x01,
        0x00, 0x00, 0x00, 0x02, 0x74, 0x30
    });
}

TEST(MessageCodec, AgentInfoRequest) {
    expect_codec(tad::AgentInfoRequestMessage{}, {});
}

TEST(MessageCodec, AgentInfoResponse) {
    tad::AgentInfoResponseMessage message;
    message.state = 2;
    message.server = "srv";
    message.name = "MAC";
    message.last_reject_code = 101;
    message.last_reject_message = "x";
    expect_codec(message, {
        0x02,
        0x00, 0x00, 0x00, 0x03, 0x73, 0x72, 0x76,
        0x00, 0x00, 0x00, 0x03, 0x4D, 0x41, 0x43,
        0x00, 0x65,
        0x00, 0x00, 0x00, 0x01, 0x78
    });
}

// --- type numbers and default values

TEST(MessageCodec, TypeNumbersMatchSpec) {
    EXPECT_EQ(static_cast<int>(tad::HelloMessage::type), 0x01);
    EXPECT_EQ(static_cast<int>(tad::WelcomeMessage::type), 0x02);
    EXPECT_EQ(static_cast<int>(tad::StatusMessage::type), 0x03);
    EXPECT_EQ(static_cast<int>(tad::PingMessage::type), 0x04);
    EXPECT_EQ(static_cast<int>(tad::PingAckMessage::type), 0x05);
    EXPECT_EQ(static_cast<int>(tad::GoodbyeMessage::type), 0x06);
    EXPECT_EQ(static_cast<int>(tad::IpcHelloMessage::type), 0x80);
    EXPECT_EQ(static_cast<int>(tad::AgentInfoRequestMessage::type), 0x81);
    EXPECT_EQ(static_cast<int>(tad::AgentInfoResponseMessage::type), 0x82);
}

// A message whose fields were never set must send zeros, not leftover memory.
// Declared without {}, because {} would zero the members even if they had no initializer.
TEST(MessageCodec, UnsetFieldsAreSentAsZero) {
    tad::MessageCodec codec;
    tad::HelloMessage hello;
    tad::WelcomeMessage welcome;
    tad::StatusMessage status;
    tad::GoodbyeMessage goodbye;
    tad::IpcHelloMessage ipc_hello;
    tad::AgentInfoResponseMessage info;
    EXPECT_EQ(codec.encode(hello), Bytes(10, 0x00));
    EXPECT_EQ(codec.encode(welcome), Bytes(4, 0x00));
    EXPECT_EQ(codec.encode(status), Bytes(6, 0x00));
    EXPECT_EQ(codec.encode(goodbye), Bytes(6, 0x00));
    EXPECT_EQ(codec.encode(ipc_hello), Bytes(6, 0x00));
    EXPECT_EQ(codec.encode(info), Bytes(15, 0x00));
}

// --- field contents

TEST(MessageCodec, LargestIntegersSurvive) {
    tad::WelcomeMessage message;
    message.version = 0xFFFF;
    message.ping_interval_s = 0xFFFF;
    expect_codec(message, {0xFF, 0xFF, 0xFF, 0xFF});
}

TEST(MessageCodec, StringWithZeroByteAndUtf8Survives) {
    const std::string name("a\0\xC3\xA9", 4);
    tad::HelloMessage message;
    message.name = name;
    tad::MessageCodec codec;
    const std::optional<tad::HelloMessage> decoded = codec.decode<tad::HelloMessage>(codec.encode(message));
    ASSERT_TRUE(decoded.has_value());
    EXPECT_EQ(decoded->name, name);
}

// The codec checks only the format. Whether a value makes sense is the caller's decision.
TEST(MessageCodec, ValuesAreNotJudged) {
    tad::MessageCodec codec;
    const std::optional<tad::StatusMessage> status =
        codec.decode<tad::StatusMessage>({0xFF, 0xFE, 0x00, 0x00, 0x00, 0x00});
    ASSERT_TRUE(status.has_value());
    EXPECT_EQ(status->code, 0xFFFE);
    EXPECT_TRUE(status->message.empty());
}

// --- hostile input

// A string length far beyond the payload must be refused, without a huge allocation.
TEST(MessageCodec, HugeStringLengthIsRejected) {
    tad::MessageCodec codec;
    const Bytes payload{0x00, 0x01, 0xFF, 0xFF, 0xFF, 0xFF, 0x4D, 0x41, 0x43};
    EXPECT_FALSE(codec.decode<tad::HelloMessage>(payload).has_value());
}

// The name's length is one too large, so it swallows the first byte of join_key.
TEST(MessageCodec, ShiftedFieldBoundaryIsRejected) {
    tad::MessageCodec codec;
    const Bytes payload{
        0x00, 0x01,
        0x00, 0x00, 0x00, 0x04, 0x4D, 0x41, 0x43,
        0x00, 0x00, 0x00, 0x01, 0x6B
    };
    EXPECT_FALSE(codec.decode<tad::HelloMessage>(payload).has_value());
}

TEST(MessageCodec, EncodeFieldAboveLimitThrows) {
    tad::MessageCodec codec;
    tad::StatusMessage message;
    message.message = std::string(tad::MaxPayloadSize + 1, 'x');
    EXPECT_THROW(static_cast<void>(codec.encode(message)), std::length_error);
}
