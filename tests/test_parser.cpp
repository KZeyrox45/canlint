#include <gtest/gtest.h>

#include <fstream>
#include <sstream>
#include <string>

#include "dbc/parser.h"
#include "diagnostics.h"

using dbc::parse_database;

namespace {

// Fixtures sit next to the sources; the path comes from CMake so the test never hardcodes one.
std::string load(const char* name) {
  const std::string path = std::string(CANLINT_FIXTURES_DIR) + "/" + name;
  std::ifstream in(path, std::ios::binary);
  EXPECT_TRUE(in.is_open()) << path;
  std::ostringstream text;
  text << in.rdbuf();
  return text.str();
}

}  // namespace

TEST(Parser, ReadsMessageAndSignal) {
  DiagnosticSink d;
  auto db = parse_database(load("minimal.dbc"), d);
  ASSERT_EQ(db.messages.size(), 1u);
  EXPECT_EQ(db.messages[0].id, 100u);
  EXPECT_EQ(db.messages[0].length, 8u);
  ASSERT_EQ(db.messages[0].signals.size(), 2u);
  EXPECT_EQ(db.messages[0].signals[0].factor, 0.25);
  EXPECT_FALSE(db.messages[0].signals[0].is_signed);
  EXPECT_EQ(db.messages[0].signals[0].receivers.size(), 1u);
}

TEST(Parser, SkipsUnknownSectionWithoutAborting) {
  DiagnosticSink d;
  auto db = parse_database(load("unknown_section.dbc"), d);
  EXPECT_EQ(db.messages.size(), 1u);
  EXPECT_TRUE(d.has_code("DBC0100"));
}

TEST(Parser, ParsesMultiplexorAndMuxedValue) {
  DiagnosticSink d;
  auto db = parse_database(load("mux.dbc"), d);
  EXPECT_TRUE(db.messages[0].signals[0].is_multiplexor);
  EXPECT_EQ(db.messages[0].signals[1].mux_value, 2);
  EXPECT_EQ(db.messages[0].signals[2].mux_value, 3);
  EXPECT_TRUE(db.messages[0].signals[2].is_signed);
}

// Some producers write the bare lowercase marker `m` instead of `M`.
TEST(Parser, AcceptsLowercaseBareMultiplexorMarker) {
  const std::string src =
      "BO_ 100 Muxed: 8 ECU\n"
      " SG_ Mode m : 0|8@1+ (1,0) [0|255] \"\" ECU\n"
      " SG_ Speed m2 : 8|16@1+ (1,0) [0|65535] \"\" ECU\n";
  DiagnosticSink d;
  auto db = parse_database(src, d);
  EXPECT_FALSE(d.has_code("DBC0100"));
  ASSERT_EQ(db.messages.size(), 1u);
  ASSERT_EQ(db.messages[0].signals.size(), 2u);
  EXPECT_TRUE(db.messages[0].signals[0].is_multiplexor);
  EXPECT_EQ(db.messages[0].signals[0].mux_value, -1);
  EXPECT_FALSE(db.messages[0].signals[1].is_multiplexor);
  EXPECT_EQ(db.messages[0].signals[1].mux_value, 2);
}

// An overflowing literal must be a malformed number, not an infinite factor.
TEST(Parser, RejectsNonFiniteNumber) {
  const std::string src =
      "VERSION \"1.0\"\n"
      "BO_ 100 Status: 8 ECU\n"
      " SG_ X : 0|8@1+ (1e999,0) [0|0] \"\" ECU\n";
  DiagnosticSink d;
  auto db = parse_database(src, d);
  EXPECT_TRUE(d.has_code("DBC0100"));
  ASSERT_EQ(db.messages.size(), 1u);
  EXPECT_TRUE(db.messages[0].signals.empty());
}

// SIG_VALTYPE_ carries 1 or 2 only; the same token also covers values that fit the uint32_t
// token but not int.
TEST(Parser, SigValtypeRejectsOutOfRangeValue) {
  for (const char* value : {"3", "4294967295", "4294967296"}) {
    SCOPED_TRACE(value);
    const std::string src =
        "VERSION \"1.0\"\n"
        "BO_ 100 Status: 8 ECU\n"
        " SG_ Speed : 0|16@1+ (0.25,0) [0|16383.75] \"km/h\" Vector__XXX\n"
        "SIG_VALTYPE_ 100 Speed : " +
        std::string(value) + " ;\n";
    DiagnosticSink d;
    auto db = parse_database(src, d);
    EXPECT_TRUE(d.has_code("DBC0100"));
    ASSERT_EQ(db.messages.size(), 1u);
    ASSERT_EQ(db.messages[0].signals.size(), 1u);
    EXPECT_EQ(db.messages[0].signals[0].valtype, 0);
  }
}

// SIG_VALTYPE_ must not abort parsing when it names a signal that does not exist.
TEST(Parser, SigValtypeOnUnknownSignalWarnsAndContinues) {
  const std::string src =
      "VERSION \"1.0\"\n"
      "BO_ 100 Status: 8 ECU\n"
      " SG_ Speed : 0|16@1+ (0.25,0) [0|16383.75] \"km/h\" Vector__XXX\n"
      "SIG_VALTYPE_ 100 Ghost : 1\n";
  DiagnosticSink d;
  auto db = parse_database(src, d);
  EXPECT_TRUE(d.has_code("DBC0101"));
  ASSERT_EQ(db.messages.size(), 1u);
  ASSERT_EQ(db.messages[0].signals.size(), 1u);
  EXPECT_EQ(db.messages[0].signals[0].valtype, 0);
}

// Positive path of the same statement, so a broken lookup cannot pass unnoticed.
TEST(Parser, SigValtypeSetsKnownSignal) {
  const std::string src =
      "VERSION \"1.0\"\n"
      "BO_ 100 Status: 8 ECU\n"
      " SG_ Speed : 0|16@1+ (0.25,0) [0|16383.75] \"km/h\" Vector__XXX\n"
      "SIG_VALTYPE_ 100 Speed : 1\n";
  DiagnosticSink d;
  auto db = parse_database(src, d);
  EXPECT_FALSE(d.has_code("DBC0101"));
  ASSERT_EQ(db.messages.size(), 1u);
  ASSERT_EQ(db.messages[0].signals.size(), 1u);
  EXPECT_EQ(db.messages[0].signals[0].valtype, 1);
}

// The NS_ block lists supported section names as bare words. Each one is not a section of its own,
// so they must not each become a DBC0100; only the block itself is reported.
TEST(Parser, SkipsNsBlockWithoutParsingItsEntries) {
  const std::string src =
      "NS_ :\n"
      "    NS_DESC_\n"
      "    VAL_\n"
      "    SIG_VALTYPE_\n"
      "BS_:\n"
      "BU_: ECU\n"
      "BO_ 100 A: 8 ECU\n"
      " SG_ X : 0|8@1+ (1,0) [0|0] \"\" ECU\n";
  DiagnosticSink d;
  auto db = parse_database(src, d);
  ASSERT_EQ(db.messages.size(), 1u);
  std::size_t ns_warnings = 0;
  for (const auto& diag : d.all()) {
    if (diag.message.find("'NS_'") != std::string::npos) ++ns_warnings;
  }
  EXPECT_EQ(ns_warnings, 1u);
  EXPECT_FALSE(d.has_code("DBC0101"));
}

// The brief requires the diagnostic to carry the line of the token that triggered it.
TEST(Parser, DiagnosticCarriesTriggeringLine) {
  DiagnosticSink d;
  parse_database("VERSION \"1.0\"\n\nCM_ \"note\";\n", d);
  ASSERT_EQ(d.all().size(), 1u);
  EXPECT_EQ(d.all()[0].code, "DBC0100");
  EXPECT_EQ(d.all()[0].line, 3);
}

// Receivers are comma-separated. An unread comma used to strand the rest of the line, so every
// following SG_ line of the same message was reported as an unsupported top-level section.
TEST(Parser, ReadsCommaSeparatedReceiversAndKeepsSignals) {
  const std::string src =
      "BO_ 100 A: 8 ECU\n"
      " SG_ X : 0|8@1+ (1,0) [0|0] \"\" ECU,TCU\n"
      " SG_ Y : 8|8@1+ (1,0) [0|0] \"\" ECU\n";
  DiagnosticSink d;
  auto db = parse_database(src, d);
  EXPECT_FALSE(d.has_code("DBC0100"));
  ASSERT_EQ(db.messages.size(), 1u);
  ASSERT_EQ(db.messages[0].signals.size(), 2u);
  EXPECT_EQ(db.messages[0].signals[0].receivers.size(), 2u);
}
