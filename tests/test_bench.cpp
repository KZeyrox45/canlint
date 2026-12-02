#include <gtest/gtest.h>

#include <cstdint>
#include <fstream>
#include <sstream>
#include <string>

#include "bench/bench.h"
#include "dbc/ast.h"
#include "dbc/parser.h"
#include "diagnostics.h"

namespace {

// Fixtures sit next to the sources; the path comes from CMake so the test never hardcodes one.
dbc::Database load_minimal() {
  const std::string path = std::string(CANLINT_FIXTURES_DIR) + "/minimal.dbc";
  std::ifstream in(path, std::ios::binary);
  EXPECT_TRUE(in.is_open()) << path;
  std::ostringstream text;
  text << in.rdbuf();
  DiagnosticSink diags;
  return dbc::parse_database(text.str(), diags);
}

}  // namespace

TEST(Bench, ZeroFramesIsZeroed) {
  const BenchResult result = run_bench(load_minimal(), 0);
  EXPECT_EQ(result.frames, 0u);
  EXPECT_EQ(result.peak_rss_kb, 0u);
  EXPECT_DOUBLE_EQ(result.frames_per_second, 0.0);
}

TEST(Bench, MeasuresThousandFrames) {
  const BenchResult result = run_bench(load_minimal(), 1000);
  EXPECT_EQ(result.frames, 1000u);
  EXPECT_GT(result.frames_per_second, 0.0);
  EXPECT_GT(result.peak_rss_kb, 0u);
}
