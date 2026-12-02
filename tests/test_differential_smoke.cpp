#include <gtest/gtest.h>

#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <fstream>
#include <iterator>
#include <sstream>
#include <string>
#include <string_view>
#include <vector>

#include "dbc/parser.h"
#include "decode/decoder.h"
#include "diagnostics.h"
#include "frame.h"
#include "io/logreader.h"

// The decoder is compared against cantools-generated output for the minimal DBC. The fixture is
// committed so CI never needs Python or cantools; tools/oracle.py regenerates it.
namespace {

constexpr double kTolerance = 1e-9;

std::string read_file(const std::string& path) {
  std::ifstream in(path, std::ios::binary);
  if (!in) return {};
  return std::string(std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>());
}

std::vector<std::string> split_lines(const std::string& text) {
  std::vector<std::string> lines;
  std::istringstream in(text);
  std::string line;
  while (std::getline(in, line)) {
    if (!line.empty() && line.back() == '\r') line.pop_back();
    if (!line.empty()) lines.push_back(line);
  }
  return lines;
}

// The line shape is fixed by the decoder contract, so this parses exactly that shape instead of
// growing a general JSON parser just for a test.
struct DecodedLine {
  uint64_t t = 0;
  uint32_t id = 0;
  std::string msg;
  std::vector<std::pair<std::string, double>> signals;
};

std::string_view after(std::string_view text, std::string_view key) {
  const std::size_t pos = text.find(key);
  return pos == std::string_view::npos ? std::string_view{} : text.substr(pos + key.size());
}

bool parse_number(std::string_view text, double& out) {
  const std::string copy(text);
  char* end = nullptr;
  out = std::strtod(copy.c_str(), &end);
  return end != copy.c_str() && static_cast<std::size_t>(end - copy.c_str()) == copy.size();
}

bool parse_decoded_line(const std::string& line, DecodedLine& out) {
  std::string_view rest = after(line, "\"t\":");
  const std::size_t t_end = rest.find(',');
  if (t_end == std::string_view::npos) return false;
  double t = 0;
  if (!parse_number(rest.substr(0, t_end), t)) return false;
  out.t = static_cast<uint64_t>(t);

  rest = after(rest, "\"id\":");
  const std::size_t id_end = rest.find(',');
  if (id_end == std::string_view::npos) return false;
  double id = 0;
  if (!parse_number(rest.substr(0, id_end), id)) return false;
  out.id = static_cast<uint32_t>(id);

  rest = after(rest, "\"msg\":\"");
  const std::size_t msg_end = rest.find('"');
  if (msg_end == std::string_view::npos) return false;
  out.msg = std::string(rest.substr(0, msg_end));

  rest = after(rest, "\"sig\":{");
  if (rest.empty()) return false;
  if (rest.front() == '}') return true;
  while (true) {
    const std::size_t name_end = rest.find('"');
    if (name_end == std::string_view::npos) return false;
    rest.remove_prefix(name_end + 1);
    const std::size_t close = rest.find('"');
    if (close == std::string_view::npos) return false;
    const std::string name(rest.substr(0, close));
    rest.remove_prefix(close + 1);
    if (rest.empty() || rest.front() != ':') return false;
    rest.remove_prefix(1);

    const std::size_t value_end = rest.find_first_of(",}");
    if (value_end == std::string_view::npos) return false;
    double value = 0;
    if (!parse_number(rest.substr(0, value_end), value)) return false;
    out.signals.emplace_back(name, value);
    rest.remove_prefix(value_end);
    if (rest.front() == '}') break;
    if (rest.front() != ',') return false;
    rest.remove_prefix(1);
    if (rest.empty() || rest.front() != '"') return false;
    // Leave the opening quote in place; the loop's find consumes it.
  }
  return true;
}

bool close_enough(double actual, double expected) {
  if (std::isnan(expected)) return std::isnan(actual);
  const double diff = std::fabs(actual - expected);
  if (expected == 0.0) return diff <= kTolerance;
  return diff <= kTolerance * std::fabs(expected);
}

}  // namespace

TEST(Differential, MatchesCantoolsFixture) {
  const std::string fixtures = CANLINT_FIXTURES_DIR;

  const std::string dbc_text = read_file(fixtures + "/minimal.dbc");
  ASSERT_FALSE(dbc_text.empty());

  DiagnosticSink diags;
  const dbc::Database db = dbc::parse_database(dbc_text, diags);
  ASSERT_TRUE(dbc::has_messages(db));

  std::ifstream frames_in(fixtures + "/minimal_frames.jsonl", std::ios::binary);
  ASSERT_TRUE(frames_in.is_open()) << "run tools/gen_frames.py to create the fixture";

  Decoder decoder(db);
  std::ostringstream decoded;
  const std::unique_ptr<LogReader> reader = open_csv(frames_in);
  Frame frame;
  while (reader->next(frame)) decoder.decode(frame, decoded);

  const std::string expected_text = read_file(fixtures + "/minimal_expected.jsonl");
  ASSERT_FALSE(expected_text.empty()) << "run tools/oracle.py to create the fixture";

  const std::vector<std::string> expected = split_lines(expected_text);
  const std::vector<std::string> actual = split_lines(decoded.str());
  ASSERT_EQ(actual.size(), expected.size());

  for (std::size_t i = 0; i < expected.size(); ++i) {
    SCOPED_TRACE("line " + std::to_string(i + 1) + ": " + actual[i]);
    DecodedLine want;
    DecodedLine got;
    ASSERT_TRUE(parse_decoded_line(expected[i], want)) << expected[i];
    ASSERT_TRUE(parse_decoded_line(actual[i], got)) << actual[i];

    EXPECT_EQ(got.t, want.t);
    EXPECT_EQ(got.id, want.id);
    EXPECT_EQ(got.msg, want.msg);
    ASSERT_EQ(got.signals.size(), want.signals.size());
    for (std::size_t s = 0; s < want.signals.size(); ++s) {
      EXPECT_EQ(got.signals[s].first, want.signals[s].first);
      EXPECT_TRUE(close_enough(got.signals[s].second, want.signals[s].second))
          << want.signals[s].first << " expected " << want.signals[s].second << " actual "
          << got.signals[s].second;
    }
  }
}
