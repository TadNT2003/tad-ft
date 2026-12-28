#include "tad/common/byte_writer.h"
#include "tad/common/byte_reader.h"
#include <gtest/gtest.h>
#include <vector>
#include <cstdint>
#include <stdexcept>
#include <string>
#include <string_view>

TEST(ByteWriter, NewBufferEmpty) {
    tad::ByteWriter writer;
    const std::vector<std::uint8_t> expected{};
    EXPECT_EQ(writer.bytes(), expected);
}

TEST(ByteWriter, WriteU8AppendsOneByte) {
    tad::ByteWriter writer;
    writer.write_u8(0xAB);
    const std::vector<std::uint8_t> expected{0xAB};
    EXPECT_EQ(writer.bytes(), expected);
}

TEST(ByteWriter, WriteU16BigEndian) {
    tad::ByteWriter writer;
    writer.write_u16(0x1234);
    const std::vector<std::uint8_t> expected{0x12, 0x34};
    EXPECT_EQ(writer.bytes(), expected);
}

TEST(ByteWriter, WriteU16ZeroFirstByte) {
    tad::ByteWriter writer;
    writer.write_u16(0x00FF);
    const std::vector<std::uint8_t> expected{0x00, 0xFF};
    EXPECT_EQ(writer.bytes(), expected);
}

TEST(ByteWriter, WriteU32BigEndian) {
    tad::ByteWriter writer;
    writer.write_u32(0x12345678);
    const std::vector<std::uint8_t> expected{0x12, 0x34, 0x56, 0x78};
    EXPECT_EQ(writer.bytes(), expected);
}

TEST(ByteWriter, WriteU32ZeroFirstByte) {
    tad::ByteWriter writer;
    writer.write_u32(0x00BD93FF);
    const std::vector<std::uint8_t> expected{0x00, 0xBD, 0x93, 0xFF};
    EXPECT_EQ(writer.bytes(), expected);
}

TEST(ByteWriter, WriteU64BigEndian) {
    tad::ByteWriter writer;
    writer.write_u64(0x0123456789ABCDEF);
    const std::vector<std::uint8_t> expected{0x01, 0x23, 0x45, 0x67, 0x89, 0xAB, 0xCD, 0xEF};
    EXPECT_EQ(writer.bytes(), expected);
}

TEST(ByteWriter, WriteU64ZeroFirstByte) {
    tad::ByteWriter writer;
    writer.write_u64(0x0087DFF0487BCA9E);
    const std::vector<std::uint8_t> expected{0x00, 0x87, 0xDF, 0xF0, 0x48, 0x7B, 0xCA, 0x9E};
    EXPECT_EQ(writer.bytes(), expected);
}

TEST(ByteWriter, ClearEmpty) {
    tad::ByteWriter writer;
    writer.write_u16(0x1234);
    writer.clear();
    const std::vector<std::uint8_t> expected{};
    EXPECT_EQ(writer.bytes(), expected);
}

TEST(ByteWriter, WriteU8Successive) {
    tad::ByteWriter writer;
    const std::vector<std::uint8_t> expected{0xAB, 0x12, 0x00, 0xFF, 0x8B, 0xC3, 0x84};
    for (std::uint8_t value : expected) {
        writer.write_u8(value);
    }
    EXPECT_EQ(writer.bytes(), expected);
}

TEST(ByteWriter, WriteU16Successive) {
    tad::ByteWriter writer;
    const std::vector<std::uint16_t> sample{0xAB12, 0x00FF, 0x8BC3, 0x84D0};
    const std::vector<std::uint8_t> expected{0xAB, 0x12, 0x00, 0xFF, 0x8B, 0xC3, 0x84, 0xD0};
    for (std::uint16_t value : sample) {
        writer.write_u16(value);
    }
    EXPECT_EQ(writer.bytes(), expected);
}

TEST(ByteWriter, WriteU32Successive) {
    tad::ByteWriter writer;
    const std::vector<std::uint32_t> sample{0xAB1200FF, 0x00000001, 0xFEDCBA98};
    const std::vector<std::uint8_t> expected{
        0xAB, 0x12, 0x00, 0xFF,
        0x00, 0x00, 0x00, 0x01,
        0xFE, 0xDC, 0xBA, 0x98,
    };
    for (std::uint32_t value : sample) {
        writer.write_u32(value);
    }
    EXPECT_EQ(writer.bytes(), expected);
}

TEST(ByteWriter, WriteU64Successive) {
    tad::ByteWriter writer;
    const std::vector<std::uint64_t> sample{0xFEDCBA9876543210, 0x0000000000000001, 0x0000000100000000};
    const std::vector<std::uint8_t> expected{
        0xFE, 0xDC, 0xBA, 0x98, 0x76, 0x54, 0x32, 0x10,
        0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x01,
        0x00, 0x00, 0x00, 0x01, 0x00, 0x00, 0x00, 0x00,
    };
    for (std::uint64_t value : sample) {
        writer.write_u64(value);
    }
    EXPECT_EQ(writer.bytes(), expected);
}

TEST(ByteWriter, WriteMixSuccessive) {
    tad::ByteWriter writer;
    writer.write_u8(0xAB);
    writer.write_u16(0x1200);
    writer.write_u16(0xFF8B);
    writer.write_u8(0xC3);
    writer.write_u16(0x84D0);
    const std::vector<std::uint8_t> expected{0xAB, 0x12, 0x00, 0xFF, 0x8B, 0xC3, 0x84, 0xD0};
    EXPECT_EQ(writer.bytes(), expected);
}

TEST(ByteWriter, WriteMixAllWidthsSuccessive) {
    tad::ByteWriter writer;
    writer.write_u8(0x01);
    writer.write_u64(0x1122334455667788);
    writer.write_u16(0xA1A2);
    writer.write_u32(0xB1B2B3B4);
    writer.write_u8(0x02);
    const std::vector<std::uint8_t> expected{
        0x01,
        0x11, 0x22, 0x33, 0x44, 0x55, 0x66, 0x77, 0x88,
        0xA1, 0xA2,
        0xB1, 0xB2, 0xB3, 0xB4,
        0x02,
    };
    EXPECT_EQ(writer.bytes(), expected);
}

TEST(ByteWriter, WriteU16ZeroStillWritesTwoBytes) {
    tad::ByteWriter writer;
    writer.write_u16(0x0000);
    const std::vector<std::uint8_t> expected{0x00, 0x00};
    EXPECT_EQ(writer.bytes(), expected);
}

TEST(ByteWriter, WriteU32ZeroStillWritesFourBytes) {
    tad::ByteWriter writer;
    writer.write_u32(0);
    const std::vector<std::uint8_t> expected{0x00, 0x00, 0x00, 0x00};
    EXPECT_EQ(writer.bytes(), expected);
}

TEST(ByteWriter, WriteU64ZeroStillWritesEightBytes) {
    tad::ByteWriter writer;
    writer.write_u64(0);
    const std::vector<std::uint8_t> expected{0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00};
    EXPECT_EQ(writer.bytes(), expected);
}

TEST(ByteWriter, WriteAfterClearStartsFromBeginning) {
    tad::ByteWriter writer;
    writer.write_u16(0x1234);
    writer.clear();
    writer.write_u8(0xAB);
    const std::vector<std::uint8_t> expected{0xAB};
    EXPECT_EQ(writer.bytes(), expected);
}

// --- write_bytes / write_string: a u32 length, then the data

TEST(ByteWriter, WriteBytesPrefixesLength) {
    tad::ByteWriter writer;
    writer.write_bytes({0xAA, 0xBB, 0xCC});
    const std::vector<std::uint8_t> expected{0x00, 0x00, 0x00, 0x03, 0xAA, 0xBB, 0xCC};
    EXPECT_EQ(writer.bytes(), expected);
}

TEST(ByteWriter, WriteBytesEmptyWritesOnlyLength) {
    tad::ByteWriter writer;
    writer.write_bytes({});
    const std::vector<std::uint8_t> expected{0x00, 0x00, 0x00, 0x00};
    EXPECT_EQ(writer.bytes(), expected);
}

TEST(ByteWriter, WriteBytesLengthAbove255UsesSeveralBytes) {
    // 0x0102 bytes of data: the length must be 00 00 01 02, not just 02
    tad::ByteWriter writer;
    writer.write_bytes(std::vector<std::uint8_t>(0x0102, 0x5A));
    const std::vector<std::uint8_t>& written = writer.bytes();
    ASSERT_EQ(written.size(), 4u + 0x0102u);
    const std::vector<std::uint8_t> length(written.begin(), written.begin() + 4);
    const std::vector<std::uint8_t> expected_length{0x00, 0x00, 0x01, 0x02};
    EXPECT_EQ(length, expected_length);
    EXPECT_EQ(written.back(), 0x5A);
}

TEST(ByteWriter, WriteStringPrefixesLength) {
    tad::ByteWriter writer;
    writer.write_string("Hi");
    const std::vector<std::uint8_t> expected{0x00, 0x00, 0x00, 0x02, 'H', 'i'};
    EXPECT_EQ(writer.bytes(), expected);
}

TEST(ByteWriter, WriteStringEmptyWritesOnlyLength) {
    tad::ByteWriter writer;
    writer.write_string("");
    const std::vector<std::uint8_t> expected{0x00, 0x00, 0x00, 0x00};
    EXPECT_EQ(writer.bytes(), expected);
}

TEST(ByteWriter, WriteStringAcceptsStdString) {
    tad::ByteWriter writer;
    const std::string name = "DESKTOP-ABC1234";
    writer.write_string(name);
    EXPECT_EQ(writer.bytes().size(), 4u + name.size());
}

TEST(ByteWriter, WriteStringKeepsEmbeddedNullByte) {
    // A string_view knows its length, so a '\0' inside is data, not the end
    tad::ByteWriter writer;
    writer.write_string(std::string_view("a\0b", 3));
    const std::vector<std::uint8_t> expected{0x00, 0x00, 0x00, 0x03, 'a', 0x00, 'b'};
    EXPECT_EQ(writer.bytes(), expected);
}

TEST(ByteWriter, WriteStringKeepsUtf8BytesUnchanged) {
    // "é" in UTF-8 is C3 A9: two bytes, and both have the top bit set (negative as a signed char)
    tad::ByteWriter writer;
    writer.write_string("\xC3\xA9");
    const std::vector<std::uint8_t> expected{0x00, 0x00, 0x00, 0x02, 0xC3, 0xA9};
    EXPECT_EQ(writer.bytes(), expected);
}

TEST(ByteWriter, WriteMixWithStringKeepsOrder) {
    tad::ByteWriter writer;
    writer.write_u16(0x0102);
    writer.write_string("ab");
    writer.write_bytes({0xFF});
    writer.write_u8(0x7E);
    const std::vector<std::uint8_t> expected{
        0x01, 0x02,
        0x00, 0x00, 0x00, 0x02, 'a', 'b',
        0x00, 0x00, 0x00, 0x01, 0xFF,
        0x7E
    };
    EXPECT_EQ(writer.bytes(), expected);
}

// --- size limit (currently 1 MiB, the constant in byte_writer.cpp; update these if it moves or changes)

TEST(ByteWriter, WriteBytesAtLimitSucceeds) {
    tad::ByteWriter writer;
    writer.write_bytes(std::vector<std::uint8_t>(1048576, 0x00));
    EXPECT_EQ(writer.bytes().size(), 4u + 1048576u);
}

TEST(ByteWriter, WriteBytesAboveLimitThrows) {
    tad::ByteWriter writer;
    EXPECT_THROW(writer.write_bytes(std::vector<std::uint8_t>(1048577, 0x00)), std::length_error);
}

TEST(ByteWriter, WriteStringAboveLimitThrows) {
    tad::ByteWriter writer;
    const std::string text(1048577, 'x');
    EXPECT_THROW(writer.write_string(text), std::length_error);
}

TEST(ByteWriter, FailedWriteLeavesBufferUnchanged) {
    // The check happens before anything is written, so earlier fields stay intact
    tad::ByteWriter writer;
    writer.write_u8(0xAB);
    EXPECT_THROW(writer.write_bytes(std::vector<std::uint8_t>(1048577, 0x00)), std::length_error);
    EXPECT_THROW(writer.write_string(std::string(1048577, 'x')), std::length_error);
    const std::vector<std::uint8_t> expected{0xAB};
    EXPECT_EQ(writer.bytes(), expected);
}

// --- write_u24

TEST(ByteWriter, WriteU24BigEndian) {
    tad::ByteWriter writer;
    writer.write_u24(0x123456);
    const std::vector<std::uint8_t> expected{0x12, 0x34, 0x56};
    EXPECT_EQ(writer.bytes(), expected);
}

// Small values keep their leading zero bytes: always 3 bytes, never fewer.
TEST(ByteWriter, WriteU24SmallValuesStillWriteThreeBytes) {
    tad::ByteWriter writer;
    writer.write_u24(0);
    writer.write_u24(14);
    writer.write_u24(0x0100);
    const std::vector<std::uint8_t> expected{
        0x00, 0x00, 0x00,
        0x00, 0x00, 0x0E,
        0x00, 0x01, 0x00
    };
    EXPECT_EQ(writer.bytes(), expected);
}

TEST(ByteWriter, WriteU24LargestValueSucceeds) {
    tad::ByteWriter writer;
    writer.write_u24(0xFFFFFF);
    const std::vector<std::uint8_t> expected{0xFF, 0xFF, 0xFF};
    EXPECT_EQ(writer.bytes(), expected);
}

// Rejected instead of silently losing the top byte, and nothing is written.
TEST(ByteWriter, WriteU24TooLargeThrowsAndLeavesBufferUnchanged) {
    tad::ByteWriter writer;
    writer.write_u8(0xAB);
    EXPECT_THROW(writer.write_u24(0x01000000), std::out_of_range);
    EXPECT_THROW(writer.write_u24(0xFFFFFFFF), std::out_of_range);
    const std::vector<std::uint8_t> expected{0xAB};
    EXPECT_EQ(writer.bytes(), expected);
}

TEST(ByteWriter, RoundTripU24) {
    const std::vector<std::uint32_t> values{0, 1, 0xFF, 0x0100, 0xFFFF, 0x010000, 0x100000, 0x800000, 0xFFFFFF};
    tad::ByteWriter writer;
    for (std::uint32_t value : values) {
        writer.write_u24(value);
    }
    tad::ByteReader reader(writer.bytes().data(), writer.bytes().size());
    for (std::uint32_t value : values) {
        EXPECT_EQ(reader.read_u24(), value);
    }
    EXPECT_EQ(reader.remaining(), 0u);
}

// --- write_raw

// The difference from write_bytes: no length in front.
TEST(ByteWriter, WriteRawAddsNoLength) {
    tad::ByteWriter writer;
    const std::vector<std::uint8_t> data{0x00, 0xAA, 0xFF};
    writer.write_raw(data);
    EXPECT_EQ(writer.bytes(), data);
}

TEST(ByteWriter, WriteRawEmptyWritesNothing) {
    tad::ByteWriter writer;
    writer.write_u8(0xAB);
    writer.write_raw({});
    const std::vector<std::uint8_t> expected{0xAB};
    EXPECT_EQ(writer.bytes(), expected);
}

TEST(ByteWriter, WriteRawKeepsOrderWithOtherFields) {
    tad::ByteWriter writer;
    writer.write_u24(2);
    writer.write_raw({0xAA, 0xBB});
    writer.write_raw({0xCC});
    writer.write_u16(0x1234);
    const std::vector<std::uint8_t> expected{0x00, 0x00, 0x02, 0xAA, 0xBB, 0xCC, 0x12, 0x34};
    EXPECT_EQ(writer.bytes(), expected);
}
