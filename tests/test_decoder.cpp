#include <gtest/gtest.h>

#include <cstdint>
#include <memory>
#include <sstream>
#include <string>
#include <utility>
#include <vector>

#include "dbc/ast.h"
#include "decode/decoder.h"
#include "frame.h"
#include "io/logreader.h"

namespace {

dbc::Signal make_signal(std::string name, uint32_t start, uint32_t size, double factor = 1.0,
                        double offset = 0.0, int mux_value = -1) {
  dbc::Signal s;
  s.name = std::move(name);
  s.start_bit = start;
  s.size = size;
  s.little_endian = true;
  s.factor = factor;
  s.offset = offset;
  s.mux_value = mux_value;
  return s;
}

dbc::Signal make_multiplexor(std::string name, uint32_t start, uint32_t size) {
  dbc::Signal s = make_signal(std::move(name), start, size);
  s.is_multiplexor = true;
  return s;
}

dbc::Database make_database(dbc::Message message) {
  message.length = 8;
  dbc::Database db;
  db.messages.push_back(std::move(message));
  return db;
}

std::string decode_one(const dbc::Database& db, const Frame& frame) {
  Decoder decoder(db);
  std::ostringstream out;
  decoder.decode(frame, out);
  return out.str();
}

}  // namespace

TEST(Decoder, EmitsIntelSignal) {
  dbc::Message msg;
  msg.id = 0x1A2;
  msg.name = "Status";
  msg.signals = {make_signal("Speed", 0, 16, 0.5, -10.0)};
  const dbc::Database db = make_database(msg);

  Frame frame;
  frame.timestamp_us = 123;
  frame.id = 0x1A2;
  frame.data = {0x64, 0x00};  // raw 100 -> 100 * 0.5 - 10 = 40

  EXPECT_EQ(decode_one(db, frame), R"({"t":123,"id":418,"msg":"Status","sig":{"Speed":40}})"
                                   "\n");
}

TEST(Decoder, OmitsInactiveMuxSignals) {
  dbc::Message msg;
  msg.id = 200;
  msg.name = "Muxed";
  msg.signals = {make_multiplexor("Mode", 0, 8), make_signal("Speed", 8, 16, 1.0, 0.0, 2),
                 make_signal("Temp", 8, 16, 1.0, 0.0, 3)};
  const dbc::Database db = make_database(msg);

  Frame frame;
  frame.timestamp_us = 1;
  frame.id = 200;
  frame.data = {0x02, 0x64, 0x00};  // selector 2, Speed raw 100, Temp would be 100 too

  EXPECT_EQ(decode_one(db, frame), R"({"t":1,"id":200,"msg":"Muxed","sig":{"Mode":2,"Speed":100}})"
                                   "\n");
}

TEST(Decoder, CountsUnknownIds) {
  dbc::Message msg;
  msg.id = 0x123;
  msg.name = "Known";
  msg.signals = {make_signal("A", 0, 8)};
  const dbc::Database db = make_database(msg);

  Frame frame;
  frame.id = 0x7FF;
  frame.data = {0x00};

  Decoder decoder(db);
  std::ostringstream out;
  decoder.decode(frame, out);
  EXPECT_EQ(out.str(), "");
  EXPECT_EQ(decoder.unknown_ids(), 1u);

  decoder.decode(frame, out);
  EXPECT_EQ(out.str(), "");
  EXPECT_EQ(decoder.unknown_ids(), 2u);
}

TEST(Decoder, EscapesQuotesInNames) {
  dbc::Message msg;
  msg.id = 1;
  msg.name = "Msg";
  msg.signals = {make_signal("Weird\"Name", 0, 8)};
  const dbc::Database db = make_database(msg);

  Frame frame;
  frame.timestamp_us = 5;
  frame.id = 1;
  frame.data = {0x07};

  EXPECT_EQ(decode_one(db, frame), R"({"t":5,"id":1,"msg":"Msg","sig":{"Weird\"Name":7}})"
                                   "\n");
}

TEST(Decoder, EscapesControlCharacters) {
  dbc::Message msg;
  msg.id = 1;
  msg.name =
      "A\x01"
      "B";
  msg.signals = {make_signal("S", 0, 8)};
  const dbc::Database db = make_database(msg);

  Frame frame;
  frame.id = 1;
  frame.data = {0x00};

  EXPECT_EQ(decode_one(db, frame), R"({"t":0,"id":1,"msg":"A\u0001B","sig":{"S":0}})"
                                   "\n");
}

TEST(Decoder, FormatsDoublesPrecisely) {
  dbc::Message msg;
  msg.id = 1;
  msg.name = "M";
  msg.signals = {make_signal("X", 0, 8, 0.1)};
  const dbc::Database db = make_database(msg);

  Frame frame;
  frame.id = 1;
  frame.data = {0x03};  // 3 * 0.1 is not the double nearest 0.3

  EXPECT_EQ(decode_one(db, frame), R"({"t":0,"id":1,"msg":"M","sig":{"X":0.30000000000000004}})"
                                   "\n");
}

// A real candump line logs the 29-bit id with no extended flag, while the DBC stores the flag in
// bit 31 of BO_. The lookup must mask both sides and leave the logged id in the JSON.
TEST(Decoder, Matches29BitCandumpIdAgainstFlaggedDbcId) {
  dbc::Message msg;
  msg.id = 0x8047A000;
  msg.name = "Ext";
  msg.signals = {make_signal("X", 0, 8)};
  const dbc::Database db = make_database(msg);

  std::istringstream log("(1.0) can0 47A000#07\n");
  const std::unique_ptr<LogReader> reader = open_candump(log);
  Frame frame;
  ASSERT_TRUE(reader->next(frame));
  EXPECT_EQ(frame.id, 0x47A000u);

  EXPECT_EQ(decode_one(db, frame), R"({"t":1000000,"id":4694016,"msg":"Ext","sig":{"X":7}})"
                                   "\n");
}

// A log that does carry the flag (the format gen_frames.py writes) must match the same message.
TEST(Decoder, FlaggedLogIdMatchesFlaggedDbcId) {
  dbc::Message msg;
  msg.id = 0x8047A000;
  msg.name = "Ext";
  msg.signals = {make_signal("X", 0, 8)};
  const dbc::Database db = make_database(msg);

  Frame frame;
  frame.id = 0x8047A000;
  frame.data = {0x07};

  // 0x8047A000 = 2152177664: the logged id is unchanged by masking.
  EXPECT_EQ(decode_one(db, frame), R"({"t":0,"id":2152177664,"msg":"Ext","sig":{"X":7}})"
                                   "\n");
}

// The CLI rejects a database with no BO_ lines; this is the predicate it uses.
TEST(Decoder, DatabaseWithoutMessagesIsUnusable) {
  EXPECT_FALSE(dbc::has_messages(dbc::Database{}));

  dbc::Message msg;
  msg.id = 1;
  msg.name = "M";
  EXPECT_TRUE(dbc::has_messages(make_database(msg)));
}
