#include <gtest/gtest.h>

#include <cstdint>
#include <sstream>
#include <string>
#include <vector>

#include "frame.h"
#include "io/logreader.h"

namespace {

// Number of frames a reader yields before EOF; malformed lines must not appear here.
int drain(LogReader& reader, Frame& frame) {
  int valid = 0;
  while (reader.next(frame)) ++valid;
  return valid;
}

}  // namespace

TEST(Candump, ParsesStandardLine) {
  std::istringstream in("(1700000000.123456) can0 1A2#DEADBEEF\n");
  auto r = open_candump(in);
  Frame f;
  ASSERT_TRUE(r->next(f));
  EXPECT_EQ(f.id, 0x1A2u);
  EXPECT_EQ(f.timestamp_us, 1700000000123456ull);
  EXPECT_EQ(f.data.size(), 4u);
  EXPECT_EQ(f.data, (std::vector<uint8_t>{0xDE, 0xAD, 0xBE, 0xEF}));
  EXPECT_EQ(r->skipped_lines(), 0u);
}

TEST(Candump, SkipsMalformedLinesAndCounts) {
  std::istringstream in("garbage\n(1.0) can0 1#\n(1.0) can0 1#ABC\n(1.0) can0 1#DEADBEEF\n");
  auto r = open_candump(in);
  Frame f;
  int ok = 0;
  while (r->next(f)) ++ok;
  EXPECT_EQ(ok, 1);
  EXPECT_EQ(r->skipped_lines(), 3u);
}

TEST(Candump, RemoteFrameIsSkippedAndCounted) {
  std::istringstream in("(1.0) can0 1A2#R\n");
  auto r = open_candump(in);
  Frame f;
  EXPECT_FALSE(r->next(f));
  EXPECT_EQ(r->skipped_lines(), 1u);
}

// (1.5) means 1.5 s, so the fractional field pads on the right to six digits.
TEST(Candump, FractionalPartShorterThanSixDigitsIsPadded) {
  std::istringstream in("(1.5) can0 1A2#00\n");
  auto r = open_candump(in);
  Frame f;
  ASSERT_TRUE(r->next(f));
  EXPECT_EQ(f.timestamp_us, 1500000ull);
}

TEST(Candump, CrlfLineEndingsAreAccepted) {
  std::istringstream in("(1.0) can0 1A2#00\r\n");
  auto r = open_candump(in);
  Frame f;
  ASSERT_TRUE(r->next(f));
  EXPECT_EQ(f.id, 0x1A2u);
  EXPECT_EQ(r->skipped_lines(), 0u);
}

TEST(Candump, EofLeavesFrameUnchanged) {
  std::istringstream in("(1.0) can0 1A2#DEADBEEF\n");
  auto r = open_candump(in);
  Frame f;
  ASSERT_TRUE(r->next(f));
  const Frame before = f;
  EXPECT_FALSE(r->next(f));
  EXPECT_EQ(f.timestamp_us, before.timestamp_us);
  EXPECT_EQ(f.id, before.id);
  EXPECT_EQ(f.data, before.data);
}

TEST(Csv, ParsesHeaderAndRow) {
  std::istringstream in("timestamp_us,id,data_hex\n100,1A2,0102\n");
  auto r = open_csv(in);
  Frame f;
  ASSERT_TRUE(r->next(f));
  EXPECT_EQ(f.timestamp_us, 100u);
  EXPECT_EQ(f.id, 0x1A2u);
  EXPECT_EQ(f.data, (std::vector<uint8_t>{0x01, 0x02}));
  EXPECT_EQ(r->skipped_lines(), 0u);
}

// The second row must replace the first payload, not append to it.
TEST(Csv, EmptyDataFieldYieldsEmptyFrame) {
  std::istringstream in("timestamp_us,id,data_hex\n100,1A2,0102\n101,1A2,\n");
  auto r = open_csv(in);
  Frame f;
  ASSERT_TRUE(r->next(f));
  EXPECT_EQ(f.data.size(), 2u);
  ASSERT_TRUE(r->next(f));
  EXPECT_EQ(f.timestamp_us, 101u);
  EXPECT_TRUE(f.data.empty());
  EXPECT_EQ(r->skipped_lines(), 0u);
}

TEST(Csv, MalformedRowsAreCounted) {
  const std::string too_long(130, 'A');  // 65 bytes, one past the CAN FD limit
  std::istringstream in(
      "timestamp_us,id,data_hex\n"
      "100,1A2,0102,extra\n"
      "100,1G2,01\n"
      "100,1A2,0\n"
      "100,123456789,00\n"
      "100,1A2," +
      too_long + "\n100,1A2,0102\n");
  auto r = open_csv(in);
  Frame f;
  EXPECT_EQ(drain(*r, f), 1);
  EXPECT_EQ(r->skipped_lines(), 5u);
}

TEST(Csv, HeaderWithDifferentNamesIsCounted) {
  std::istringstream in("time,id,data\n100,1A2,00\n");
  auto r = open_csv(in);
  Frame f;
  EXPECT_EQ(drain(*r, f), 1);
  EXPECT_EQ(r->skipped_lines(), 1u);
}

TEST(LogReader, RepeatedNextAfterEofStaysFalse) {
  std::istringstream candump_in("garbage\n(1.0) can0 1#00\n");
  auto candump_reader = open_candump(candump_in);
  Frame f;
  ASSERT_TRUE(candump_reader->next(f));
  ASSERT_FALSE(candump_reader->next(f));
  const uint64_t candump_skipped = candump_reader->skipped_lines();
  EXPECT_FALSE(candump_reader->next(f));
  EXPECT_FALSE(candump_reader->next(f));
  EXPECT_EQ(candump_reader->skipped_lines(), candump_skipped);

  std::istringstream csv_in("timestamp_us,id,data_hex\n100,1A2,00\n");
  auto csv_reader = open_csv(csv_in);
  ASSERT_TRUE(csv_reader->next(f));
  ASSERT_FALSE(csv_reader->next(f));
  const uint64_t csv_skipped = csv_reader->skipped_lines();
  EXPECT_FALSE(csv_reader->next(f));
  EXPECT_EQ(csv_reader->skipped_lines(), csv_skipped);
}
