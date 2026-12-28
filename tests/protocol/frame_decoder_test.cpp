#include "tad/protocol/frame_decoder.h"
#include "tad/protocol/frame.h"
#include "tad/common/constants.h"
#include <gtest/gtest.h>
#include <cstddef>
#include <cstdint>
#include <vector>

namespace {
    using Bytes = std::vector<std::uint8_t>;

    // Header written by hand, so these tests don't depend on ByteWriter or a frame encoder.
    Bytes make_header(std::size_t length, std::uint8_t type, std::uint8_t flags, std::uint16_t request_id) {
        return {
            static_cast<std::uint8_t>((length >> 16) & 0xFF),
            static_cast<std::uint8_t>((length >> 8) & 0xFF),
            static_cast<std::uint8_t>(length & 0xFF),
            type,
            flags,
            static_cast<std::uint8_t>((request_id >> 8) & 0xFF),
            static_cast<std::uint8_t>(request_id & 0xFF)
        };
    }

    Bytes make_frame(std::uint8_t type, std::uint16_t request_id, const Bytes& payload) {
        Bytes bytes = make_header(payload.size(), type, 0x00, request_id);
        bytes.insert(bytes.end(), payload.begin(), payload.end());
        return bytes;
    }

    // Payload whose neighbouring bytes differ, so a shifted copy is noticed.
    Bytes make_payload(std::size_t size) {
        Bytes payload(size);
        for (std::size_t i = 0; i < size; i++) {
            payload[i] = static_cast<std::uint8_t>(i * 31 + 1);
        }
        return payload;
    }

    void feed_all(tad::FrameDecoder& decoder, const Bytes& bytes) {
        decoder.feed(bytes.data(), bytes.size());
    }

    void append(Bytes& to, const Bytes& from) {
        to.insert(to.end(), from.begin(), from.end());
    }
}

// --- one frame

TEST(FrameDecoder, SingleFrame) {
    const Bytes sample{0x00, 0x00, 0x02, 0x04, 0x00, 0x12, 0x34, 0xAA, 0xBB};
    const Bytes expected_payload{0xAA, 0xBB};
    tad::FrameDecoder decoder;
    tad::Frame frame;
    feed_all(decoder, sample);
    ASSERT_EQ(decoder.next(frame), tad::FrameDecodeResult::FrameReady);
    EXPECT_EQ(frame.type, 0x04);
    EXPECT_EQ(frame.flags, 0x00);
    EXPECT_EQ(frame.request_id, 0x1234);
    EXPECT_EQ(frame.payload, expected_payload);
    EXPECT_EQ(decoder.next(frame), tad::FrameDecodeResult::NeedMoreBytes);
}

// A frame without a payload (Ping, Goodbye) must be handed out once, not forever.
TEST(FrameDecoder, EmptyPayloadIsReturnedOnce) {
    tad::FrameDecoder decoder;
    tad::Frame frame;
    feed_all(decoder, make_frame(0x06, 3, {}));
    ASSERT_EQ(decoder.next(frame), tad::FrameDecodeResult::FrameReady);
    EXPECT_EQ(frame.type, 0x06);
    EXPECT_EQ(frame.request_id, 3);
    EXPECT_TRUE(frame.payload.empty());
    EXPECT_EQ(decoder.next(frame), tad::FrameDecodeResult::NeedMoreBytes);
}

// Sizes below, at and above the header size: mixing up the two offsets fails here.
TEST(FrameDecoder, SmallPayloadSizes) {
    for (std::size_t size = 0; size <= 2 * tad::FrameHeaderSize + 1; size++) {
        const Bytes payload = make_payload(size);
        tad::FrameDecoder decoder;
        tad::Frame frame;
        feed_all(decoder, make_frame(0x04, 1, payload));
        ASSERT_EQ(decoder.next(frame), tad::FrameDecodeResult::FrameReady) << "payload size " << size;
        ASSERT_EQ(frame.payload, payload) << "payload size " << size;
        ASSERT_EQ(decoder.next(frame), tad::FrameDecodeResult::NeedMoreBytes) << "payload size " << size;
    }
}

// Three different length bytes, so any wrong byte order gives another length.
TEST(FrameDecoder, LengthIsBigEndian) {
    const Bytes payload = make_payload(0x010203);
    tad::FrameDecoder decoder;
    tad::Frame frame;
    feed_all(decoder, make_frame(0x04, 1, payload));
    ASSERT_EQ(decoder.next(frame), tad::FrameDecodeResult::FrameReady);
    EXPECT_TRUE(frame.payload == payload);
}

// The decoder doesn't judge types, flags or ids: the layer above does.
TEST(FrameDecoder, HeaderFieldsArePassedThrough) {
    tad::FrameDecoder decoder;
    tad::Frame frame;
    feed_all(decoder, make_header(0, 0x00, 0x00, 0x0000));
    feed_all(decoder, make_header(0, 0xFF, 0xA5, 0xFFFF));
    ASSERT_EQ(decoder.next(frame), tad::FrameDecodeResult::FrameReady);
    EXPECT_EQ(frame.type, 0x00);
    EXPECT_EQ(frame.flags, 0x00);
    EXPECT_EQ(frame.request_id, 0x0000);
    ASSERT_EQ(decoder.next(frame), tad::FrameDecodeResult::FrameReady);
    EXPECT_EQ(frame.type, 0xFF);
    EXPECT_EQ(frame.flags, 0xA5);
    EXPECT_EQ(frame.request_id, 0xFFFF);
}

// --- incomplete input

TEST(FrameDecoder, NothingFed) {
    tad::FrameDecoder decoder;
    tad::Frame frame;
    EXPECT_EQ(decoder.next(frame), tad::FrameDecodeResult::NeedMoreBytes);
    decoder.feed(nullptr, 0);
    EXPECT_EQ(decoder.next(frame), tad::FrameDecodeResult::NeedMoreBytes);
}

TEST(FrameDecoder, ByteByByte) {
    const Bytes payload = make_payload(10);
    const Bytes sample = make_frame(0x04, 0x1234, payload);
    tad::FrameDecoder decoder;
    tad::Frame frame;
    for (std::size_t i = 0; i + 1 < sample.size(); i++) {
        decoder.feed(&sample[i], 1);
        ASSERT_EQ(decoder.next(frame), tad::FrameDecodeResult::NeedMoreBytes) << "after byte " << i;
    }
    decoder.feed(&sample.back(), 1);
    ASSERT_EQ(decoder.next(frame), tad::FrameDecodeResult::FrameReady);
    EXPECT_EQ(frame.request_id, 0x1234);
    EXPECT_EQ(frame.payload, payload);
}

// Two frames cut into two reads at every possible position.
TEST(FrameDecoder, EverySplitPoint) {
    const Bytes payload1 = make_payload(9);
    const Bytes payload2{0xCC};
    Bytes sample = make_frame(0x04, 1, payload1);
    append(sample, make_frame(0x05, 2, payload2));

    for (std::size_t split = 0; split <= sample.size(); split++) {
        tad::FrameDecoder decoder;
        tad::Frame frame;
        std::vector<tad::Frame> frames;
        decoder.feed(sample.data(), split);
        while (frames.size() < 3 && decoder.next(frame) == tad::FrameDecodeResult::FrameReady) frames.push_back(frame);
        decoder.feed(sample.data() + split, sample.size() - split);
        while (frames.size() < 3 && decoder.next(frame) == tad::FrameDecodeResult::FrameReady) frames.push_back(frame);

        ASSERT_EQ(frames.size(), 2u) << "split at " << split;
        ASSERT_EQ(frames[0].request_id, 1) << "split at " << split;
        ASSERT_EQ(frames[0].payload, payload1) << "split at " << split;
        ASSERT_EQ(frames[1].request_id, 2) << "split at " << split;
        ASSERT_EQ(frames[1].payload, payload2) << "split at " << split;
    }
}

TEST(FrameDecoder, NeedMoreBytesLeavesFrameUnchanged) {
    const Bytes old_payload{0x01, 0x02};
    tad::FrameDecoder decoder;
    tad::Frame frame{0x7E, 0x11, 0x2222, old_payload};
    Bytes sample = make_frame(0x04, 1, make_payload(10));
    sample.pop_back();
    feed_all(decoder, sample);
    ASSERT_EQ(decoder.next(frame), tad::FrameDecodeResult::NeedMoreBytes);
    EXPECT_EQ(frame.type, 0x7E);
    EXPECT_EQ(frame.flags, 0x11);
    EXPECT_EQ(frame.request_id, 0x2222);
    EXPECT_EQ(frame.payload, old_payload);
}

// --- several frames

TEST(FrameDecoder, ManyFramesInOneFeed) {
    const std::uint16_t count = 1000;
    Bytes sample;
    for (std::uint16_t i = 0; i < count; i++) {
        append(sample, make_frame(0x04, i, make_payload(i % 20u)));
    }
    tad::FrameDecoder decoder;
    tad::Frame frame;
    feed_all(decoder, sample);
    for (std::uint16_t i = 0; i < count; i++) {
        ASSERT_EQ(decoder.next(frame), tad::FrameDecodeResult::FrameReady) << "frame " << i;
        ASSERT_EQ(frame.request_id, i);
        ASSERT_EQ(frame.payload, make_payload(i % 20u)) << "frame " << i;
    }
    EXPECT_EQ(decoder.next(frame), tad::FrameDecodeResult::NeedMoreBytes);
}

// The caller's loop reuses one Frame: nothing of the previous payload may remain.
TEST(FrameDecoder, ReusedFrameIsReplaced) {
    const Bytes long_payload = make_payload(20);
    const Bytes short_payload = make_payload(8);
    tad::FrameDecoder decoder;
    tad::Frame frame;
    feed_all(decoder, make_frame(0x04, 1, long_payload));
    feed_all(decoder, make_frame(0x04, 2, short_payload));
    feed_all(decoder, make_frame(0x04, 3, {}));
    ASSERT_EQ(decoder.next(frame), tad::FrameDecodeResult::FrameReady);
    EXPECT_EQ(frame.payload, long_payload);
    ASSERT_EQ(decoder.next(frame), tad::FrameDecodeResult::FrameReady);
    EXPECT_EQ(frame.payload, short_payload);
    ASSERT_EQ(decoder.next(frame), tad::FrameDecodeResult::FrameReady);
    EXPECT_TRUE(frame.payload.empty());
}

// A frame owns its payload: later decoder activity doesn't change it.
TEST(FrameDecoder, FrameOwnsItsPayload) {
    const Bytes payload = make_payload(12);
    Bytes input = make_frame(0x04, 1, payload);
    tad::FrameDecoder decoder;
    tad::Frame first;
    tad::Frame second;
    feed_all(decoder, input);
    ASSERT_EQ(decoder.next(first), tad::FrameDecodeResult::FrameReady);
    input.assign(input.size(), 0xEE);
    feed_all(decoder, make_frame(0x04, 2, make_payload(5000)));
    ASSERT_EQ(decoder.next(second), tad::FrameDecodeResult::FrameReady);
    EXPECT_EQ(first.request_id, 1);
    EXPECT_EQ(first.payload, payload);
}

// --- size limit

TEST(FrameDecoder, LargestAllowedPayload) {
    const Bytes payload = make_payload(1048576);
    tad::FrameDecoder decoder;
    tad::Frame frame;
    feed_all(decoder, make_frame(0x04, 1, payload));
    ASSERT_EQ(decoder.next(frame), tad::FrameDecodeResult::FrameReady);
    EXPECT_TRUE(frame.payload == payload);
    EXPECT_EQ(decoder.next(frame), tad::FrameDecodeResult::NeedMoreBytes);
}

// Rejected from the header alone, without waiting for any payload.
TEST(FrameDecoder, OneByteOverLimit) {
    const Bytes sample{0x10, 0x00, 0x01, 0x04, 0x00, 0x12, 0x34};
    tad::FrameDecoder decoder;
    tad::Frame frame;
    decoder.feed(sample.data(), sample.size() - 1);
    EXPECT_EQ(decoder.next(frame), tad::FrameDecodeResult::NeedMoreBytes);
    decoder.feed(&sample.back(), 1);
    EXPECT_EQ(decoder.next(frame), tad::FrameDecodeResult::FrameTooLarge);
    EXPECT_EQ(decoder.rejected_request_id(), 0x1234);
}

TEST(FrameDecoder, LargestLengthValue) {
    tad::FrameDecoder decoder;
    tad::Frame frame;
    feed_all(decoder, make_header(0xFFFFFF, 0x04, 0x00, 0xFFFF));
    EXPECT_EQ(decoder.next(frame), tad::FrameDecodeResult::FrameTooLarge);
    EXPECT_EQ(decoder.rejected_request_id(), 0xFFFF);
}

TEST(FrameDecoder, FrameTooLargeLeavesFrameUnchanged) {
    const Bytes old_payload{0x01, 0x02};
    tad::FrameDecoder decoder;
    tad::Frame frame{0x7E, 0x11, 0x2222, old_payload};
    feed_all(decoder, make_header(tad::MaxPayloadSize + 1, 0x04, 0x00, 1));
    ASSERT_EQ(decoder.next(frame), tad::FrameDecodeResult::FrameTooLarge);
    EXPECT_EQ(frame.type, 0x7E);
    EXPECT_EQ(frame.flags, 0x11);
    EXPECT_EQ(frame.request_id, 0x2222);
    EXPECT_EQ(frame.payload, old_payload);
}

// Valid bytes after the error, in the same feed or a later one, must not revive the stream.
TEST(FrameDecoder, FrameTooLargeIsSticky) {
    Bytes sample = make_header(tad::MaxPayloadSize + 1, 0x04, 0x00, 0x1234);
    append(sample, make_frame(0x04, 2, {0xAA}));
    tad::FrameDecoder decoder;
    tad::Frame frame;
    feed_all(decoder, sample);
    ASSERT_EQ(decoder.next(frame), tad::FrameDecodeResult::FrameTooLarge);
    EXPECT_EQ(decoder.next(frame), tad::FrameDecodeResult::FrameTooLarge);
    feed_all(decoder, make_frame(0x04, 3, {0xBB}));
    EXPECT_EQ(decoder.next(frame), tad::FrameDecodeResult::FrameTooLarge);
    EXPECT_EQ(decoder.rejected_request_id(), 0x1234);
}

TEST(FrameDecoder, ValidFrameBeforeTooLarge) {
    const Bytes payload = make_payload(8);
    Bytes sample = make_frame(0x04, 1, payload);
    append(sample, make_header(tad::MaxPayloadSize + 1, 0x04, 0x00, 2));
    tad::FrameDecoder decoder;
    tad::Frame frame;
    feed_all(decoder, sample);
    ASSERT_EQ(decoder.next(frame), tad::FrameDecodeResult::FrameReady);
    EXPECT_EQ(frame.request_id, 1);
    EXPECT_EQ(frame.payload, payload);
    EXPECT_EQ(decoder.next(frame), tad::FrameDecodeResult::FrameTooLarge);
    EXPECT_EQ(decoder.rejected_request_id(), 2);
}
