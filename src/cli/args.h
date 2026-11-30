#pragma once

#include <cstdint>
#include <iostream>
#include <optional>
#include <string>

struct CliOptions {
  std::string command;
  std::string dbc_path;
  std::string log_path;
  uint64_t frames = 1000000;
};

// Returns std::nullopt when the command line is invalid; the caller prints usage and exits 2.
std::optional<CliOptions> parse_args(int argc, char** argv);

void print_usage(std::ostream& out);
