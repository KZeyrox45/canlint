#include "cli/args.h"

#include <charconv>
#include <string_view>

namespace {

bool is_known_command(const std::string& command) {
  return command == "lint" || command == "decode" || command == "bench";
}

std::optional<uint64_t> parse_count(std::string_view text) {
  uint64_t value = 0;
  const auto [end, error] = std::from_chars(text.data(), text.data() + text.size(), value);
  if (error != std::errc() || end != text.data() + text.size()) return std::nullopt;
  return value;
}

}  // namespace

std::optional<CliOptions> parse_args(int argc, char** argv) {
  if (argc < 3) {
    return std::nullopt;
  }
  CliOptions opts;
  opts.command = argv[1];
  if (!is_known_command(opts.command)) {
    return std::nullopt;
  }
  opts.dbc_path = argv[2];
  if (opts.command == "bench") {
    for (int i = 3; i < argc; ++i) {
      const std::string_view arg = argv[i];
      if (arg != "--frames" || i + 1 >= argc) return std::nullopt;
      const std::optional<uint64_t> frames = parse_count(argv[++i]);
      if (!frames.has_value()) return std::nullopt;
      opts.frames = *frames;
    }
    return opts;
  }
  if (opts.command == "lint") {
    if (argc > 4) return std::nullopt;
    return opts;
  }
  if (argc > 3) {
    opts.log_path = argv[3];
    if (argc > 4) return std::nullopt;
  }
  return opts;
}

void print_usage(std::ostream& out) {
  out << "usage: canlint <lint|decode|bench> <dbc-path> [log-path]\n"
      << "\n"
      << "commands:\n"
      << "  lint    report problems in a DBC file\n"
      << "  decode  decode a CAN log using a DBC file\n"
      << "  bench   measure streaming decode throughput\n"
      << "\n"
      << "lint also accepts --json to print the report as JSON.\n"
      << "bench also accepts --frames N (default 1000000).\n"
      << "decode and bench print rule diagnostics to stderr but still exit 0.\n";
}
