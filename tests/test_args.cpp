#include <gtest/gtest.h>

#include "cli/args.h"

TEST(Args, ParsesLint) {
  const char* argv[] = {"canlint", "lint", "a.dbc"};
  auto opts = parse_args(3, const_cast<char**>(argv));
  ASSERT_TRUE(opts.has_value());
  EXPECT_EQ(opts->command, "lint");
  EXPECT_EQ(opts->dbc_path, "a.dbc");
}

TEST(Args, RejectsUnknownCommand) {
  const char* argv[] = {"canlint", "frobnicate", "a.dbc"};
  EXPECT_FALSE(parse_args(3, const_cast<char**>(argv)).has_value());
}

TEST(Args, ParsesBenchFrames) {
  const char* argv[] = {"canlint", "bench", "a.dbc", "--frames", "200000"};
  auto opts = parse_args(5, const_cast<char**>(argv));
  ASSERT_TRUE(opts.has_value());
  EXPECT_EQ(opts->frames, 200000u);
}

TEST(Args, RejectsBadBenchFrames) {
  const char* argv[] = {"canlint", "bench", "a.dbc", "--frames", "many"};
  EXPECT_FALSE(parse_args(5, const_cast<char**>(argv)).has_value());
}
