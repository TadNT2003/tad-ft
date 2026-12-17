#include "tad/common/byte_writer.h"
#include <gtest/gtest.h>
#include <vector>
#include <cstdint>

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
