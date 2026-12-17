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

TEST(ByteWriter, WriteU16ZeroStillWritesTwoBytes) {
    tad::ByteWriter writer;
    writer.write_u16(0x0000);
    const std::vector<std::uint8_t> expected{0x00, 0x00};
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
