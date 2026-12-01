#include "cli/args.h"

namespace {

bool is_known_command(const std::string& command) {
  return command == "lint" || command == "decode" || command == "bench";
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
  if (argc > 3) {
    opts.log_path = argv[3];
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
      << "lint also accepts --json to print the report as JSON.\n";
}
