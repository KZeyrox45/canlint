#include <gtest/gtest.h>

#include <cstdint>
#include <optional>
#include <vector>

#include "dbc/bitcodec.h"

namespace {

dbc::Signal make_signal(uint32_t start, uint32_t size, bool little_endian) {
  dbc::Signal s;
  s.start_bit = start;
  s.size = size;
  s.little_endian = little_endian;
  return s;
}

}  // namespace

TEST(BitCodec, IntelByteAligned) {  // 0x12 at byte 0
  dbc::Signal s = make_signal(/*start*/ 0, /*size*/ 8, /*le*/ true);
  std::vector<uint8_t> p{0x12, 0x34};
  EXPECT_EQ(dbc::extract_raw(s, p), 0x12u);
}

// start 4, size 8: bits 4..7 of byte 0 are b0..b3 (1,0,0,0), bits 0..3 of byte 1 are b4..b7
// (0,0,1,0), so the value is 0b0100_0001 = 0x41.
TEST(BitCodec, IntelCrossesByteBoundary) {
  dbc::Signal s = make_signal(4, 8, true);
  std::vector<uint8_t> p{0x12, 0x34};
  EXPECT_EQ(dbc::extract_raw(s, p), 0x41u);
}

TEST(BitCodec, MotorolaByteAligned) {  // start 7, size 8 -> 0x12
  dbc::Signal s = make_signal(7, 8, false);
  std::vector<uint8_t> p{0x12, 0x34};
  EXPECT_EQ(dbc::extract_raw(s, p), 0x12u);
}

TEST(BitCodec, MotorolaCrossesByte) {  // start 3, size 8 -> bits 3..0 of byte0, then 7..4 of byte1
  dbc::Signal s = make_signal(3, 8, false);
  std::vector<uint8_t> p{0x12, 0x34};
  EXPECT_EQ(dbc::extract_raw(s, p), 0x23u);
}

TEST(BitCodec, RejectsSignalPastPayload) {
  dbc::Signal s = make_signal(60, 8, true);  // needs bits 60..67
  std::vector<uint8_t> p{0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00};
  EXPECT_EQ(dbc::extract_raw(s, p), std::nullopt);
}

// 64 bits must fill the accumulator without ever shifting by 64.
TEST(BitCodec, SixtyFourBitsFillsTheWholeValue) {
  dbc::Signal s = make_signal(0, 64, true);
  std::vector<uint8_t> p{0x01, 0x02, 0x03, 0x04, 0x05, 0x06, 0x07, 0x08};
  EXPECT_EQ(dbc::extract_raw(s, p), 0x0807060504030201ull);
}

TEST(BitCodec, RejectsEmptySignal) {
  dbc::Signal s = make_signal(0, 0, true);
  std::vector<uint8_t> p{0x12, 0x34};
  EXPECT_EQ(dbc::extract_raw(s, p), std::nullopt);
}

TEST(BitCodec, RejectsSignalWiderThanSixtyFourBits) {
  dbc::Signal s = make_signal(0, 65, true);
  std::vector<uint8_t> p(9, 0xFF);
  EXPECT_EQ(dbc::extract_raw(s, p), std::nullopt);
}

// Bit 0 of a byte is followed by bit 7 of the next byte: the walk never continues at bit 1.
TEST(BitCodec, MotorolaWrapsAtTheEndOfAByte) {
  dbc::Signal s = make_signal(7, 12, false);
  std::vector<uint8_t> p{0x12, 0x34};
  EXPECT_EQ(dbc::extract_raw(s, p), 0x123u);
}

// Motorola's walk is not monotonic: the first byte wraps to 15, which is outside a one-byte
// payload even though the last bit (0) is inside it.
TEST(BitCodec, RejectsMotorolaSignalPastPayload) {
  dbc::Signal s = make_signal(3, 12, false);
  std::vector<uint8_t> p{0xFF};
  EXPECT_EQ(dbc::extract_raw(s, p), std::nullopt);
}

// A full 64-bit Motorola signal reads MSB first from the first byte.
TEST(BitCodec, MotorolaSixtyFourBits) {
  dbc::Signal s = make_signal(7, 64, false);
  std::vector<uint8_t> p{0x01, 0x02, 0x03, 0x04, 0x05, 0x06, 0x07, 0x08};
  EXPECT_EQ(dbc::extract_raw(s, p), 0x0102030405060708ull);
}

// The final bit of the payload is still readable; the bound is inclusive.
TEST(BitCodec, AcceptsExactlyTheLastBit) {
  dbc::Signal s = make_signal(15, 1, true);
  std::vector<uint8_t> p{0x00, 0x80};
  EXPECT_EQ(dbc::extract_raw(s, p), 1u);
}

TEST(BitCodec, RejectsPayloadShorterThanSignal) {
  dbc::Signal s = make_signal(0, 16, true);
  std::vector<uint8_t> p{0x12};
  EXPECT_EQ(dbc::extract_raw(s, p), std::nullopt);
}
