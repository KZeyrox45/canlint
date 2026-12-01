#include <gtest/gtest.h>

#include <cstdint>
#include <optional>
#include <vector>

#include "dbc/physical.h"

namespace {

dbc::Signal make_signal(uint32_t start, uint32_t size, bool little_endian, bool is_signed,
                        double factor, double offset, int valtype = 0) {
  dbc::Signal s;
  s.start_bit = start;
  s.size = size;
  s.little_endian = little_endian;
  s.is_signed = is_signed;
  s.factor = factor;
  s.offset = offset;
  s.valtype = valtype;
  return s;
}

}  // namespace

TEST(Physical, UnsignedAppliesFactorAndOffset) {  // factor 0.25, offset -40
  auto sig = make_signal(0, 8, true, /*signed*/ false, 0.25, -40.0);
  EXPECT_DOUBLE_EQ(dbc::to_physical(sig, 200), 10.0);
}

TEST(Physical, SignedEightBitMinusOne) {  // 0xFF, size 8, signed
  auto sig = make_signal(0, 8, true, true, 1.0, 0.0);
  EXPECT_DOUBLE_EQ(dbc::to_physical(sig, 0xFF), -1.0);
}

TEST(Physical, SignedTwelveBitNegative) {  // 0xFFF -> -1
  auto sig = make_signal(0, 12, true, true, 1.0, 0.0);
  EXPECT_DOUBLE_EQ(dbc::to_physical(sig, 0xFFF), -1.0);
}

TEST(Physical, SignedSixtyFourBitNegative) {  // 0xFFFF...FF -> -1
  auto sig = make_signal(0, 64, true, true, 1.0, 0.0);
  EXPECT_DOUBLE_EQ(dbc::to_physical(sig, ~0ull), -1.0);
}

// 1.5f is 0x3FC00000; little-endian payload puts its low byte first.
TEST(Physical, Float32OneAndAHalf) {
  auto sig = make_signal(0, 32, true, false, 1.0, 0.0, /*valtype*/ 1);
  std::vector<uint8_t> p{0x00, 0x00, 0xC0, 0x3F};
  auto v = dbc::decode_signal(sig, p);
  ASSERT_TRUE(v.has_value());
  EXPECT_DOUBLE_EQ(*v, 1.5);
}

TEST(Physical, Float32WithWrongSizeIsRejected) {
  auto sig = make_signal(0, 16, true, false, 1.0, 0.0, 1);
  std::vector<uint8_t> p{0x00, 0x00};
  EXPECT_EQ(dbc::decode_signal(sig, p), std::nullopt);
}

TEST(Physical, NegativeFactor) {  // 3 * -2 = -6
  auto sig = make_signal(0, 8, true, false, -2.0, 0.0);
  EXPECT_DOUBLE_EQ(dbc::to_physical(sig, 3), -6.0);
}

// Float values are scaled too: 1.5 * 2 + 1 = 4.
TEST(Physical, Float32AppliesOffset) {
  auto sig = make_signal(0, 32, true, false, 2.0, 1.0, 1);
  std::vector<uint8_t> p{0x00, 0x00, 0xC0, 0x3F};
  auto v = dbc::decode_signal(sig, p);
  ASSERT_TRUE(v.has_value());
  EXPECT_DOUBLE_EQ(*v, 4.0);
}

// 1.5 as binary64 is 0x3FF8000000000000, low byte first on the wire.
TEST(Physical, Double64OneAndAHalf) {
  auto sig = make_signal(0, 64, true, false, 1.0, 0.0, /*valtype*/ 2);
  std::vector<uint8_t> p{0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0xF8, 0x3F};
  auto v = dbc::decode_signal(sig, p);
  ASSERT_TRUE(v.has_value());
  EXPECT_DOUBLE_EQ(*v, 1.5);
}

// Factor 0 multiplies to 0 instead of dividing; only the offset survives.
TEST(Physical, ZeroFactorLeavesOffset) {
  auto sig = make_signal(0, 8, true, false, 0.0, 7.5);
  EXPECT_DOUBLE_EQ(dbc::to_physical(sig, 200), 7.5);
}
