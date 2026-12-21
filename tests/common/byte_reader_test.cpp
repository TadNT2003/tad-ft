#include "tad/common/byte_reader.h"
#include "tad/common/byte_writer.h"
#include <gtest/gtest.h>
#include <vector>
#include <cstdint>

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
