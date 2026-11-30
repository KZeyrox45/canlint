#include <iostream>

#include "cli/args.h"

namespace {

int run_lint(const CliOptions&) {
  std::cout << "not implemented\n";
  return 0;
}

int run_decode(const CliOptions&) {
  std::cout << "not implemented\n";
  return 0;
}

int run_bench(const CliOptions&) {
  std::cout << "not implemented\n";
  return 0;
}

}  // namespace

int main(int argc, char** argv) {
  const std::optional<CliOptions> opts = parse_args(argc, argv);
  if (!opts.has_value()) {
    print_usage(std::cerr);
    return 2;
  }
  if (opts->command == "lint") {
    return run_lint(*opts);
  }
  if (opts->command == "decode") {
    return run_decode(*opts);
  }
  if (opts->command == "bench") {
    return run_bench(*opts);
  }
  return 2;
}
