#include <gtest/gtest.h>

#include <string>
#include <vector>

#include "dbc/bits.h"
#include "dbc/parser.h"
#include "dbc/validator.h"
#include "diagnostics.h"
#include "report/json_report.h"

namespace {

dbc::Database parse_text(const std::string& src, DiagnosticSink& sink) {
  return dbc::parse_database(src, sink);
}

// Every rule test builds its database from source text so the rule table and the parser
// cannot drift apart unnoticed.
std::size_t count_code(const DiagnosticSink& sink, const std::string& code) {
  std::size_t count = 0;
  for (const auto& item : sink.all()) {
    if (item.code == code) ++count;
  }
  return count;
}

}  // namespace

TEST(Bits, IntelStartsAtLeastSignificantBit) {
  dbc::Signal s;
  s.start_bit = 8;
  s.size = 4;
  s.little_endian = true;
  EXPECT_EQ(occupied_bits(s), (std::vector<int>{8, 9, 10, 11}));
}

// Motorola walks down from the start bit and wraps from bit 0 of a byte to bit 7 of the
// previous one; the codec reads the result front to back.
TEST(Bits, MotorolaWalksDownAndWrapsBytes) {
  dbc::Signal s;
  s.start_bit = 3;
  s.size = 8;
  s.little_endian = false;
  EXPECT_EQ(occupied_bits(s), (std::vector<int>{3, 2, 1, 0, 15, 14, 13, 12}));
}

TEST(Bits, EmptySignalOccupiesNothing) {
  dbc::Signal s;
  s.start_bit = 7;
  s.size = 0;
  EXPECT_TRUE(occupied_bits(s).empty());
}

TEST(Validator, ReportsOverlappingSignals) {
  const std::string src =
      "BO_ 100 A: 8 ECU\n"
      " SG_ X : 0|16@1+ (1,0) [0|0] \"\" ECU\n"
      " SG_ Y : 8|8@1+ (1,0) [0|0] \"\" ECU\n";
  DiagnosticSink parse_diags;
  DiagnosticSink diags;
  validate(parse_text(src, parse_diags), diags);
  EXPECT_TRUE(diags.has_code("DBC0001"));
}

TEST(Validator, ZeroFactorIsAnError) {
  const std::string src =
      "BO_ 100 A: 8 ECU\n"
      " SG_ X : 0|8@1+ (0,0) [0|0] \"\" ECU\n";
  DiagnosticSink parse_diags;
  DiagnosticSink diags;
  validate(parse_text(src, parse_diags), diags);
  EXPECT_TRUE(diags.has_code("DBC0007"));
}

TEST(Validator, SignalBeyondPayloadIsAnError) {
  const std::string src =
      "BO_ 100 A: 8 ECU\n"
      " SG_ X : 60|8@1+ (1,0) [0|0] \"\" ECU\n";
  DiagnosticSink parse_diags;
  DiagnosticSink diags;
  validate(parse_text(src, parse_diags), diags);
  EXPECT_TRUE(diags.has_code("DBC0002"));
}

TEST(Validator, DuplicateMessageIdIsAnError) {
  const std::string src =
      "BO_ 100 First: 8 ECU\n"
      " SG_ X : 0|8@1+ (1,0) [0|0] \"\" ECU\n"
      "BO_ 100 Second: 8 ECU\n"
      " SG_ Y : 0|8@1+ (1,0) [0|0] \"\" ECU\n";
  DiagnosticSink parse_diags;
  DiagnosticSink diags;
  validate(parse_text(src, parse_diags), diags);
  EXPECT_TRUE(diags.has_code("DBC0003"));
}

TEST(Validator, DuplicateSignalNameIsAnError) {
  const std::string src =
      "BO_ 100 A: 8 ECU\n"
      " SG_ X : 0|8@1+ (1,0) [0|0] \"\" ECU\n"
      " SG_ X : 8|8@1+ (1,0) [0|0] \"\" ECU\n";
  DiagnosticSink parse_diags;
  DiagnosticSink diags;
  validate(parse_text(src, parse_diags), diags);
  EXPECT_TRUE(diags.has_code("DBC0004"));
}

TEST(Validator, MultiplexorWithoutMuxedSignalWarns) {
  const std::string src =
      "BO_ 100 A: 8 ECU\n"
      " SG_ Mux M : 0|8@1+ (1,0) [0|0] \"\" ECU\n";
  DiagnosticSink parse_diags;
  DiagnosticSink diags;
  validate(parse_text(src, parse_diags), diags);
  EXPECT_EQ(count_code(diags, "DBC0005"), 1u);
}

TEST(Validator, MuxedSignalWithoutMultiplexorWarns) {
  const std::string src =
      "BO_ 100 A: 8 ECU\n"
      " SG_ Val m2 : 8|8@1+ (1,0) [0|0] \"\" ECU\n";
  DiagnosticSink parse_diags;
  DiagnosticSink diags;
  validate(parse_text(src, parse_diags), diags);
  EXPECT_EQ(count_code(diags, "DBC0005"), 1u);
}

TEST(Validator, StartBitAbove63IsAnError) {
  const std::string src =
      "BO_ 100 A: 8 ECU\n"
      " SG_ X : 64|8@1+ (1,0) [0|0] \"\" ECU\n";
  DiagnosticSink parse_diags;
  DiagnosticSink diags;
  validate(parse_text(src, parse_diags), diags);
  EXPECT_TRUE(diags.has_code("DBC0006"));
}

TEST(Validator, SignalWiderThan64BitsIsAnError) {
  const std::string src =
      "BO_ 100 A: 8 ECU\n"
      " SG_ X : 0|65@1+ (1,0) [0|0] \"\" ECU\n";
  DiagnosticSink parse_diags;
  DiagnosticSink diags;
  validate(parse_text(src, parse_diags), diags);
  EXPECT_TRUE(diags.has_code("DBC0006"));
}

TEST(Validator, ValueTableWithUnknownReferenceWarns) {
  const std::string src =
      "BO_ 100 A: 8 ECU\n"
      " SG_ X : 0|8@1+ (1,0) [0|0] \"\" ECU\n"
      "VAL_ 999 X 1 \"a\" ;\n"
      "VAL_ 100 Nope 1 \"a\" ;\n";
  DiagnosticSink parse_diags;
  DiagnosticSink diags;
  validate(parse_text(src, parse_diags), diags);
  EXPECT_EQ(count_code(diags, "DBC0008"), 2u);
}

TEST(Validator, MessageLongerThan64BytesIsAnError) {
  const std::string src =
      "BO_ 100 A: 65 ECU\n"
      " SG_ X : 0|8@1+ (1,0) [0|0] \"\" ECU\n";
  DiagnosticSink parse_diags;
  DiagnosticSink diags;
  validate(parse_text(src, parse_diags), diags);
  EXPECT_TRUE(diags.has_code("DBC0009"));
}

TEST(Validator, ZeroSizeSignalIsAnError) {
  const std::string src =
      "BO_ 100 A: 8 ECU\n"
      " SG_ X : 0|0@1+ (1,0) [0|0] \"\" ECU\n";
  DiagnosticSink parse_diags;
  DiagnosticSink diags;
  validate(parse_text(src, parse_diags), diags);
  EXPECT_TRUE(diags.has_code("DBC0010"));
}

// Ruling A: two signals under the same multiplexor with different mux values are never in the
// same frame, so sharing bits is legal.
TEST(Validator, MuxedSignalsWithDifferentValuesMayShareBits) {
  const std::string src =
      "BO_ 100 A: 8 ECU\n"
      " SG_ Mux M : 0|8@1+ (1,0) [0|0] \"\" ECU\n"
      " SG_ Two m2 : 8|8@1+ (1,0) [0|0] \"\" ECU\n"
      " SG_ Three m3 : 8|8@1+ (1,0) [0|0] \"\" ECU\n";
  DiagnosticSink parse_diags;
  DiagnosticSink diags;
  validate(parse_text(src, parse_diags), diags);
  EXPECT_FALSE(diags.has_code("DBC0001"));
}

// Ruling A: an untagged signal is present in every frame, so it still collides with a muxed one.
TEST(Validator, MuxedSignalOverlapsPlainSignal) {
  const std::string src =
      "BO_ 100 A: 8 ECU\n"
      " SG_ Plain : 8|8@1+ (1,0) [0|0] \"\" ECU\n"
      " SG_ Two m2 : 8|8@1+ (1,0) [0|0] \"\" ECU\n";
  DiagnosticSink parse_diags;
  DiagnosticSink diags;
  validate(parse_text(src, parse_diags), diags);
  EXPECT_TRUE(diags.has_code("DBC0001"));
}

// Ruling B: a 64-byte CAN FD frame may place a signal anywhere inside its payload, so the
// Classic-CAN start-bit bound must not fire.
TEST(Validator, CanFdStartBitBeyond63IsAllowed) {
  const std::string src =
      "BO_ 100 A: 64 ECU\n"
      " SG_ X : 300|8@1+ (1,0) [0|0] \"\" ECU\n";
  DiagnosticSink parse_diags;
  DiagnosticSink diags;
  validate(parse_text(src, parse_diags), diags);
  EXPECT_FALSE(diags.has_code("DBC0006"));
  EXPECT_FALSE(diags.has_code("DBC0002"));
}

TEST(Validator, DuplicateMuxValueIsAnError) {
  const std::string src =
      "BO_ 100 A: 8 ECU\n"
      " SG_ Mux M : 0|8@1+ (1,0) [0|0] \"\" ECU\n"
      " SG_ First m2 : 8|8@1+ (1,0) [0|0] \"\" ECU\n"
      " SG_ Second m2 : 16|8@1+ (1,0) [0|0] \"\" ECU\n";
  DiagnosticSink parse_diags;
  DiagnosticSink diags;
  validate(parse_text(src, parse_diags), diags);
  EXPECT_TRUE(diags.has_code("DBC0011"));
}

TEST(Validator, ValtypeOnNarrowSignalIsAnError) {
  const std::string src =
      "BO_ 100 A: 8 ECU\n"
      " SG_ X : 0|8@1+ (1,0) [0|0] \"\" ECU\n"
      "SIG_VALTYPE_ 100 X : 1\n";
  DiagnosticSink parse_diags;
  DiagnosticSink diags;
  validate(parse_text(src, parse_diags), diags);
  EXPECT_TRUE(diags.has_code("DBC0012"));
}

// A diagnostic must point at the statement that caused it, not at the message that owns it.
TEST(Validator, DiagnosticCarriesSignalLine) {
  const std::string src =
      "VERSION \"1.0\"\n"
      "BO_ 100 A: 8 ECU\n"
      " SG_ X : 0|8@1+ (0,0) [0|0] \"\" ECU\n";
  DiagnosticSink parse_diags;
  DiagnosticSink diags;
  validate(parse_text(src, parse_diags), diags);
  ASSERT_EQ(diags.all().size(), 1u);
  EXPECT_EQ(diags.all()[0].code, "DBC0007");
  EXPECT_EQ(diags.all()[0].line, 3);
}

TEST(Validator, CleanFileProducesNoDiagnostics) {
  const std::string src =
      "VERSION \"1.0\"\n"
      "BO_ 100 Status: 8 ECU\n"
      " SG_ Mux M : 0|8@1+ (1,0) [0|0] \"\" ECU\n"
      " SG_ Speed m2 : 8|8@1+ (0.25,0) [0|63.75] \"km/h\" ECU\n";
  DiagnosticSink parse_diags;
  DiagnosticSink diags;
  const dbc::Database db = parse_text(src, parse_diags);
  validate(db, diags);
  EXPECT_TRUE(diags.all().empty());
  EXPECT_FALSE(parse_diags.has_code("DBC0100"));

  const std::string json = to_json(diags.all(), db);
  EXPECT_NE(json.find("\"messages\":1,\"signals\":2,\"diagnostics\":[]"), std::string::npos)
      << json;
}

TEST(Validator, JsonCarriesSeverityAndLine) {
  const std::string src =
      "BO_ 100 A: 8 ECU\n"
      " SG_ X : 0|8@1+ (0,0) [0|0] \"\" ECU\n";
  DiagnosticSink parse_diags;
  DiagnosticSink diags;
  const dbc::Database db = parse_text(src, parse_diags);
  validate(db, diags);

  const std::string json = to_json(diags.all(), db);
  EXPECT_NE(json.find("\"code\":\"DBC0007\""), std::string::npos) << json;
  EXPECT_NE(json.find("\"severity\":\"error\""), std::string::npos) << json;
  EXPECT_NE(json.find("\"line\":2"), std::string::npos) << json;
}
