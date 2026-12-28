#include "tad/protocol/frame_encoder.h"
#include "tad/protocol/frame_decoder.h"
#include "tad/protocol/frame.h"
#include <gtest/gtest.h>
#include <cstddef>
#include <cstdint>
#include <stdexcept>
#include <vector>

namespace {
    using Bytes = std::vector<std::uint8_t>;

    // Payload whose neighbouring bytes differ, so a shifted copy is noticed.
    Bytes make_payload(std::size_t size) {
        Bytes payload(size);
        for (std::size_t i = 0; i < size; i++) {
            payload[i] = static_cast<std::uint8_t>(i * 31 + 1);
        }
        return payload;
    }
}

// --- exact bytes (written by hand, so a mistake shared with the decoder is still caught)

TEST(FrameEncoder, SingleFrame) {
    const tad::FrameEncoder encoder;
    const tad::Frame frame{0x04, 0xA5, 0x1234, {0xAA, 0xBB}};
    const Bytes expected{0x00, 0x00, 0x02, 0x04, 0xA5, 0x12, 0x34, 0xAA, 0xBB};
    EXPECT_EQ(encoder.encode(frame), expected);
}

TEST(FrameEncoder, EmptyPayloadIsOnlyAHeader) {
    const tad::FrameEncoder encoder;
    const tad::Frame frame{0x06, 0x00, 3, {}};
    const Bytes expected{0x00, 0x00, 0x00, 0x06, 0x00, 0x00, 0x03};
    EXPECT_EQ(encoder.encode(frame), expected);
}

// The Hello example in PROTOCOL.md 7.8, without the magic value in front.
TEST(FrameEncoder, HelloExampleFromSpec) {
    const Bytes payload{
        0x00, 0x01,
        0x00, 0x00, 0x00, 0x03, 0x4D, 0x41, 0x43,
        0x00, 0x00, 0x00, 0x01, 0x6B
    };
    const Bytes expected{
        0x00, 0x00, 0x0E, 0x01, 0x00, 0x00, 0x01,
        0x00, 0x01,
        0x00, 0x00, 0x00, 0x03, 0x4D, 0x41, 0x43,
        0x00, 0x00, 0x00, 0x01, 0x6B
    };
    const tad::FrameEncoder encoder;
    EXPECT_EQ(encoder.encode(tad::Frame{0x01, 0x00, 1, payload}), expected);
}

// Three different length bytes, so any wrong byte order is noticed.
TEST(FrameEncoder, LengthIsBigEndianAndCountsOnlyPayload) {
    const tad::FrameEncoder encoder;
    const Bytes bytes = encoder.encode(tad::Frame{0x04, 0x00, 1, make_payload(0x010203)});
    ASSERT_EQ(bytes.size(), 7u + 0x010203u);
    EXPECT_EQ(bytes[0], 0x01);
    EXPECT_EQ(bytes[1], 0x02);
    EXPECT_EQ(bytes[2], 0x03);
}

// --- size limit

TEST(FrameEncoder, LargestAllowedPayload) {
    const tad::FrameEncoder encoder;
    const Bytes bytes = encoder.encode(tad::Frame{0x04, 0x00, 1, make_payload(1048576)});
    ASSERT_EQ(bytes.size(), 7u + 1048576u);
    EXPECT_EQ(bytes[0], 0x10);
    EXPECT_EQ(bytes[1], 0x00);
    EXPECT_EQ(bytes[2], 0x00);
}

TEST(FrameEncoder, OneByteOverLimitThrows) {
    const tad::FrameEncoder encoder;
    const tad::Frame frame{0x04, 0x00, 1, Bytes(1048577)};
    EXPECT_THROW(static_cast<void>(encoder.encode(frame)), std::length_error);
}

// --- several calls

// Nothing of an earlier frame, or of a rejected one, may leak into the next.
TEST(FrameEncoder, CallsAreIndependent) {
    const tad::FrameEncoder encoder;
    const tad::Frame small{0x05, 0x00, 2, {0xCC}};
    const Bytes expected{0x00, 0x00, 0x01, 0x05, 0x00, 0x00, 0x02, 0xCC};
    static_cast<void>(encoder.encode(tad::Frame{0x04, 0x00, 1, make_payload(20)}));
    EXPECT_EQ(encoder.encode(small), expected);
    EXPECT_THROW(static_cast<void>(encoder.encode(tad::Frame{0x04, 0x00, 1, Bytes(1048577)})), std::length_error);
    EXPECT_EQ(encoder.encode(small), expected);
}

// --- round trip with FrameDecoder

TEST(FrameEncoder, RoundTripPayloadSizes) {
    const std::vector<std::size_t> sizes{0, 1, 6, 7, 8, 255, 256, 65535, 65536, 1048576};
    const tad::FrameEncoder encoder;
    for (std::size_t size : sizes) {
        const tad::Frame sent{0x42, 0x81, 0xFFFE, make_payload(size)};
        const Bytes bytes = encoder.encode(sent);
        tad::FrameDecoder decoder;
        tad::Frame received;
        decoder.feed(bytes.data(), bytes.size());
        ASSERT_EQ(decoder.next(received), tad::FrameDecodeResult::FrameReady) << "payload size " << size;
        EXPECT_EQ(received.type, sent.type) << "payload size " << size;
        EXPECT_EQ(received.flags, sent.flags) << "payload size " << size;
        EXPECT_EQ(received.request_id, sent.request_id) << "payload size " << size;
        EXPECT_TRUE(received.payload == sent.payload) << "payload size " << size;
        EXPECT_EQ(decoder.next(received), tad::FrameDecodeResult::NeedMoreBytes) << "payload size " << size;
    }
}

// Several encoded frames sent back to back, as on a real connection.
TEST(FrameEncoder, RoundTripStreamOfFrames) {
    const tad::FrameEncoder encoder;
    tad::FrameDecoder decoder;
    for (std::uint16_t i = 0; i < 50; i++) {
        const Bytes bytes = encoder.encode(tad::Frame{0x04, 0x00, i, make_payload(i)});
        decoder.feed(bytes.data(), bytes.size());
    }
    tad::Frame frame;
    for (std::uint16_t i = 0; i < 50; i++) {
        ASSERT_EQ(decoder.next(frame), tad::FrameDecodeResult::FrameReady) << "frame " << i;
        ASSERT_EQ(frame.request_id, i);
        ASSERT_EQ(frame.payload, make_payload(i)) << "frame " << i;
    }
    EXPECT_EQ(decoder.next(frame), tad::FrameDecodeResult::NeedMoreBytes);
}
