#include "tad/common/byte_reader.h"
#include "tad/common/byte_writer.h"
#include <gtest/gtest.h>
#include <vector>
#include <cstdint>
#include <optional>
#include <string>

TEST(ByteReader, ReadU8Full) {
    const std::vector<std::uint8_t> sample{0xAB};
    tad::ByteReader reader(sample.data(), sample.size());
    EXPECT_EQ(reader.read_u8(), 0xAB);
}

TEST(ByteReader, ReadU16Full) {
    const std::vector<std::uint8_t> sample{0xAB, 0xCD};
    tad::ByteReader reader(sample.data(), sample.size());
    EXPECT_EQ(reader.read_u16(), 0xABCD);
}

TEST(ByteReader, ReadU32Full) {
    const std::vector<std::uint8_t> sample{0x12, 0x34, 0x56, 0x78};
    tad::ByteReader reader(sample.data(), sample.size());
    EXPECT_EQ(reader.read_u32(), 0x12345678);
}

TEST(ByteReader, ReadU64Full) {
    const std::vector<std::uint8_t> sample{0x01, 0x23, 0x45, 0x67, 0x89, 0xAB, 0xCD, 0xEF};
    tad::ByteReader reader(sample.data(), sample.size());
    EXPECT_EQ(reader.read_u64(), 0x0123456789ABCDEF);
}

TEST(ByteReader, ReadU8Successive) {
    const std::vector<std::uint8_t> sample{0x01, 0x23, 0x45, 0x67, 0x89, 0xAB, 0xCD, 0xEF};
    const std::vector<std::uint8_t> expected{0x01, 0x23, 0x45, 0x67, 0x89, 0xAB, 0xCD, 0xEF};
    tad::ByteReader reader(sample.data(), sample.size());
    for (std::size_t i = 0; i < expected.size(); i++) {
        EXPECT_EQ(reader.read_u8(), expected[i]) << "at index " << i;
    }
}

TEST(ByteReader, ReadU32Successive) {
    const std::vector<std::uint8_t> sample{0x01, 0x23, 0x45, 0x67, 0x89, 0xAB, 0xCD, 0xEF};
    const std::vector<std::uint32_t> expected{0x01234567, 0x89ABCDEF};
    tad::ByteReader reader(sample.data(), sample.size());
    for (std::size_t i = 0; i < expected.size(); i++) {
        EXPECT_EQ(reader.read_u32(), expected[i]) << "at index " << i;
    }
}

TEST(ByteReader, ReadMixSuccessive) {
    const std::vector<std::uint8_t> sample{
        0x01, 0x23, 0x45, 0x67, 0x89, 0xAB, 0xCD, 0xEF,
        0xBE, 0x9F, 0x3A, 0x90, 0xE6, 0x0E, 0x00, 0xFF,
        0x00, 0x00, 0x00, 0x01, 0xFE, 0xDC, 0xBA, 0x98,
        0xAB, 0x12, 0x00, 0xFF, 0x8B, 0xC3, 0x84, 0xD0
    };
    tad::ByteReader reader(sample.data(), sample.size());
    EXPECT_EQ(reader.read_u8(), 0x01);
    EXPECT_EQ(reader.read_u64(), 0x23456789ABCDEFBE);
    EXPECT_EQ(reader.read_u8(), 0x9F);
    EXPECT_EQ(reader.read_u8(), 0x3A);
    EXPECT_EQ(reader.read_u32(), 0x90E60E00);
    EXPECT_EQ(reader.read_u32(), 0xFF000000);
    EXPECT_EQ(reader.read_u8(), 0x01);
    EXPECT_EQ(reader.read_u16(), 0xFEDC);
    EXPECT_EQ(reader.read_u64(), 0xBA98AB1200FF8BC3);
    EXPECT_EQ(reader.read_u16(), 0x84D0);
}

TEST(ByteReader, ReadU24Full) {
    const std::vector<std::uint8_t> sample{0x12, 0x34, 0x56};
    tad::ByteReader reader(sample.data(), sample.size());
    EXPECT_EQ(reader.read_u24(), 0x123456u);
    EXPECT_EQ(reader.remaining(), 0u);
}

// The high bit of each byte is set in turn, so a sign extension or a wrong shift is noticed.
TEST(ByteReader, ReadU24Boundaries) {
    const std::vector<std::uint8_t> sample{
        0x00, 0x00, 0x00,
        0x00, 0x00, 0x80,
        0x00, 0x80, 0x00,
        0x80, 0x00, 0x00,
        0x10, 0x00, 0x00,
        0xFF, 0xFF, 0xFF
    };
    const std::vector<std::uint32_t> expected{0x000000, 0x000080, 0x008000, 0x800000, 0x100000, 0xFFFFFF};
    tad::ByteReader reader(sample.data(), sample.size());
    for (std::size_t i = 0; i < expected.size(); i++) {
        EXPECT_EQ(reader.read_u24(), expected[i]) << "at index " << i;
    }
    EXPECT_EQ(reader.remaining(), 0u);
}

// Takes exactly 3 bytes: the fields around it are read correctly.
TEST(ByteReader, ReadU24BetweenOtherFields) {
    const std::vector<std::uint8_t> sample{0xAA, 0x01, 0x02, 0x03, 0xBB, 0xCC};
    tad::ByteReader reader(sample.data(), sample.size());
    EXPECT_EQ(reader.read_u8(), 0xAA);
    EXPECT_EQ(reader.read_u24(), 0x010203u);
    EXPECT_EQ(reader.remaining(), 2u);
    EXPECT_EQ(reader.read_u16(), 0xBBCC);
}

// With 1 byte left the inner u8 read succeeds, with 2 the inner u16 read does.
// Neither may move the position when the whole read fails.
TEST(ByteReader, ReadU24FailedKeepsPosition) {
    const std::vector<std::uint8_t> sample{0x01, 0x23};
    for (std::size_t size = 0; size <= sample.size(); size++) {
        tad::ByteReader reader(sample.data(), size);
        EXPECT_EQ(reader.read_u24(), std::nullopt) << "with " << size << " bytes";
        EXPECT_EQ(reader.remaining(), size) << "with " << size << " bytes";
    }
    tad::ByteReader reader(sample.data(), sample.size());
    EXPECT_EQ(reader.read_u24(), std::nullopt);
    EXPECT_EQ(reader.read_u16(), 0x0123);
}

TEST(ByteReader, ReadU32Failed) {
    const std::vector<std::uint8_t> sample{
        0x01, 0x23, 0x45
    };
    tad::ByteReader reader(sample.data(), sample.size());
    EXPECT_EQ(reader.read_u32(), std::nullopt);
    EXPECT_EQ(reader.remaining(), 3u);
}

TEST(ByteReader, ReadU64Failed) {
    const std::vector<std::uint8_t> sample{
        0x01, 0x23, 0x45, 0x67, 0x89
    };
    tad::ByteReader reader(sample.data(), sample.size());
    EXPECT_EQ(reader.read_u64(), std::nullopt);
    EXPECT_EQ(reader.remaining(), 5u);
    EXPECT_EQ(reader.read_u32(), 0x01234567);
    EXPECT_EQ(reader.read_u64(), std::nullopt);
    EXPECT_EQ(reader.remaining(), 1u);
    EXPECT_EQ(reader.read_u8(), 0x89);
    EXPECT_EQ(reader.read_u64(), std::nullopt);
    EXPECT_EQ(reader.remaining(), 0u);
}

TEST(ByteReader, EmptyInputEveryReadFails) {
    tad::ByteReader reader(nullptr, 0);
    EXPECT_EQ(reader.remaining(), 0u);
    EXPECT_EQ(reader.read_u8(), std::nullopt);
    EXPECT_EQ(reader.read_u16(), std::nullopt);
    EXPECT_EQ(reader.read_u32(), std::nullopt);
    EXPECT_EQ(reader.read_u64(), std::nullopt);
    EXPECT_EQ(reader.remaining(), 0u);
}

TEST(ByteReader, ReadOnlyWithinGivenRange) {
    // The reader views bytes 2..3 of a larger buffer, as a decoder would view one
    // message inside a receive buffer. It must not read the bytes around that range.
    const std::vector<std::uint8_t> sample{0x11, 0x22, 0xAB, 0xCD, 0x33, 0x44};
    tad::ByteReader reader(sample.data() + 2, 2);
    EXPECT_EQ(reader.read_u32(), std::nullopt);
    EXPECT_EQ(reader.read_u16(), 0xABCD);
    EXPECT_EQ(reader.read_u8(), std::nullopt);
    EXPECT_EQ(reader.remaining(), 0u);
}

TEST(ByteReader, RoundTripWithByteWriter) {
    tad::ByteWriter writer;
    writer.write_u8(0x7F);
    writer.write_u16(0xFFFF);
    writer.write_u32(0x00000000);
    writer.write_u64(0x0000000100000000);
    writer.write_u64(0xFFFFFFFFFFFFFFFF);

    const std::vector<std::uint8_t>& sample = writer.bytes();
    tad::ByteReader reader(sample.data(), sample.size());
    EXPECT_EQ(reader.read_u8(), 0x7F);
    EXPECT_EQ(reader.read_u16(), 0xFFFF);
    EXPECT_EQ(reader.read_u32(), 0x00000000u);
    EXPECT_EQ(reader.read_u64(), 0x0000000100000000u);
    EXPECT_EQ(reader.read_u64(), 0xFFFFFFFFFFFFFFFFu);
    EXPECT_EQ(reader.remaining(), 0u);
}

// --- read_bytes: a u32 length, then that many bytes

TEST(ByteReader, ReadBytesReturnsData) {
    const std::vector<std::uint8_t> sample{0x00, 0x00, 0x00, 0x03, 0xAA, 0xBB, 0xCC};
    tad::ByteReader reader(sample.data(), sample.size());
    const std::vector<std::uint8_t> expected{0xAA, 0xBB, 0xCC};
    EXPECT_EQ(reader.read_bytes(), expected);
    EXPECT_EQ(reader.remaining(), 0u);
}

TEST(ByteReader, ReadBytesEmptyIsSuccess) {
    // Length 0 is valid: an empty vector, not a failure
    const std::vector<std::uint8_t> sample{0x00, 0x00, 0x00, 0x00};
    tad::ByteReader reader(sample.data(), sample.size());
    const std::optional<std::vector<std::uint8_t>> bytes = reader.read_bytes();
    ASSERT_TRUE(bytes.has_value());
    EXPECT_TRUE(bytes->empty());
    EXPECT_EQ(reader.remaining(), 0u);
}

TEST(ByteReader, ReadBytesAdvancesPosition) {
    const std::vector<std::uint8_t> sample{0x00, 0x00, 0x00, 0x02, 0xAA, 0xBB, 0x7E};
    tad::ByteReader reader(sample.data(), sample.size());
    const std::vector<std::uint8_t> expected{0xAA, 0xBB};
    EXPECT_EQ(reader.read_bytes(), expected);
    EXPECT_EQ(reader.read_u8(), 0x7E);
    EXPECT_EQ(reader.remaining(), 0u);
}

TEST(ByteReader, ReadBytesTruncatedFailsAndKeepsPosition) {
    // Claims 5 bytes, only 2 follow
    const std::vector<std::uint8_t> sample{0x00, 0x00, 0x00, 0x05, 0x41, 0x42};
    tad::ByteReader reader(sample.data(), sample.size());
    EXPECT_EQ(reader.read_bytes(), std::nullopt);
    EXPECT_EQ(reader.remaining(), 6u);
}

TEST(ByteReader, ReadBytesHugeLengthFailsAndKeepsPosition) {
    // Claims 4 GiB with nothing behind it: must fail at once, without looping or allocating
    const std::vector<std::uint8_t> sample{0xFF, 0xFF, 0xFF, 0xFF};
    tad::ByteReader reader(sample.data(), sample.size());
    EXPECT_EQ(reader.read_bytes(), std::nullopt);
    EXPECT_EQ(reader.remaining(), 4u);
}

TEST(ByteReader, ReadBytesCutOffLengthFails) {
    // Only 3 of the 4 length bytes
    const std::vector<std::uint8_t> sample{0x00, 0x00, 0x00};
    tad::ByteReader reader(sample.data(), sample.size());
    EXPECT_EQ(reader.read_bytes(), std::nullopt);
    EXPECT_EQ(reader.remaining(), 3u);
}

TEST(ByteReader, ReadBytesLengthOneMoreThanRemainingFails) {
    // Off-by-one boundary: 3 bytes claimed, 2 present
    const std::vector<std::uint8_t> sample{0x00, 0x00, 0x00, 0x03, 0xAA, 0xBB};
    tad::ByteReader reader(sample.data(), sample.size());
    EXPECT_EQ(reader.read_bytes(), std::nullopt);
    EXPECT_EQ(reader.remaining(), 6u);
}

TEST(ByteReader, FailedReadBytesCanBeRetriedAsOtherFields) {
    // After a failure the length bytes are still there to read
    const std::vector<std::uint8_t> sample{0x00, 0x00, 0x00, 0x09, 0x41};
    tad::ByteReader reader(sample.data(), sample.size());
    EXPECT_EQ(reader.read_bytes(), std::nullopt);
    EXPECT_EQ(reader.read_u32(), 0x00000009u);
    EXPECT_EQ(reader.read_u8(), 0x41);
}

// --- read_string: same format as read_bytes

TEST(ByteReader, ReadStringReturnsText) {
    const std::vector<std::uint8_t> sample{0x00, 0x00, 0x00, 0x02, 'H', 'i'};
    tad::ByteReader reader(sample.data(), sample.size());
    EXPECT_EQ(reader.read_string(), std::string("Hi"));
    EXPECT_EQ(reader.remaining(), 0u);
}

TEST(ByteReader, ReadStringEmptyIsSuccess) {
    const std::vector<std::uint8_t> sample{0x00, 0x00, 0x00, 0x00};
    tad::ByteReader reader(sample.data(), sample.size());
    EXPECT_EQ(reader.read_string(), std::string());
    EXPECT_EQ(reader.remaining(), 0u);
}

TEST(ByteReader, ReadStringAdvancesPosition) {
    const std::vector<std::uint8_t> sample{0x00, 0x00, 0x00, 0x02, 'H', 'i', 0x7E};
    tad::ByteReader reader(sample.data(), sample.size());
    EXPECT_EQ(reader.read_string(), std::string("Hi"));
    EXPECT_EQ(reader.read_u8(), 0x7E);
    EXPECT_EQ(reader.remaining(), 0u);
}

TEST(ByteReader, ReadTwoStringsInARow) {
    // The shape of Hello: name, then join key
    const std::vector<std::uint8_t> sample{
        0x00, 0x00, 0x00, 0x02, 'P', 'C',
        0x00, 0x00, 0x00, 0x03, 'k', 'e', 'y'
    };
    tad::ByteReader reader(sample.data(), sample.size());
    EXPECT_EQ(reader.read_string(), std::string("PC"));
    EXPECT_EQ(reader.read_string(), std::string("key"));
    EXPECT_EQ(reader.remaining(), 0u);
}

TEST(ByteReader, ReadStringTruncatedFailsAndKeepsPosition) {
    const std::vector<std::uint8_t> sample{0x00, 0x00, 0x00, 0x05, 'A', 'B'};
    tad::ByteReader reader(sample.data(), sample.size());
    EXPECT_EQ(reader.read_string(), std::nullopt);
    EXPECT_EQ(reader.remaining(), 6u);
}

TEST(ByteReader, ReadStringHugeLengthFailsAndKeepsPosition) {
    const std::vector<std::uint8_t> sample{0xFF, 0xFF, 0xFF, 0xFF, 'A'};
    tad::ByteReader reader(sample.data(), sample.size());
    EXPECT_EQ(reader.read_string(), std::nullopt);
    EXPECT_EQ(reader.remaining(), 5u);
}

TEST(ByteReader, ReadStringCutOffLengthFails) {
    const std::vector<std::uint8_t> sample{0x00, 0x00};
    tad::ByteReader reader(sample.data(), sample.size());
    EXPECT_EQ(reader.read_string(), std::nullopt);
    EXPECT_EQ(reader.remaining(), 2u);
}

TEST(ByteReader, ReadStringKeepsEmbeddedNullByte) {
    const std::vector<std::uint8_t> sample{0x00, 0x00, 0x00, 0x03, 'a', 0x00, 'b'};
    tad::ByteReader reader(sample.data(), sample.size());
    EXPECT_EQ(reader.read_string(), std::string("a\0b", 3));
}

TEST(ByteReader, ReadStringKeepsUtf8Bytes) {
    const std::vector<std::uint8_t> sample{0x00, 0x00, 0x00, 0x02, 0xC3, 0xA9};
    tad::ByteReader reader(sample.data(), sample.size());
    EXPECT_EQ(reader.read_string(), std::string("\xC3\xA9"));
}

// --- round trips through ByteWriter

TEST(ByteReader, RoundTripHelloShape) {
    tad::ByteWriter writer;
    writer.write_u16(0x0001);
    writer.write_string("DESKTOP-ABC1234");
    writer.write_string("join-key-\xC3\xA9");
    writer.write_bytes({0x00, 0xFF, 0x10});
    writer.write_string("");
    writer.write_u8(0x7E);

    const std::vector<std::uint8_t>& sample = writer.bytes();
    tad::ByteReader reader(sample.data(), sample.size());
    const std::vector<std::uint8_t> expected_bytes{0x00, 0xFF, 0x10};
    EXPECT_EQ(reader.read_u16(), 0x0001);
    EXPECT_EQ(reader.read_string(), std::string("DESKTOP-ABC1234"));
    EXPECT_EQ(reader.read_string(), std::string("join-key-\xC3\xA9"));
    EXPECT_EQ(reader.read_bytes(), expected_bytes);
    EXPECT_EQ(reader.read_string(), std::string());
    EXPECT_EQ(reader.read_u8(), 0x7E);
    EXPECT_EQ(reader.remaining(), 0u);
}

TEST(ByteReader, RoundTripLargeBytes) {
    std::vector<std::uint8_t> data(70000);
    for (std::size_t i = 0; i < data.size(); i++) {
        data[i] = static_cast<std::uint8_t>(i * 31);
    }
    tad::ByteWriter writer;
    writer.write_bytes(data);

    const std::vector<std::uint8_t>& sample = writer.bytes();
    tad::ByteReader reader(sample.data(), sample.size());
    EXPECT_EQ(reader.read_bytes(), data);
    EXPECT_EQ(reader.remaining(), 0u);
}
