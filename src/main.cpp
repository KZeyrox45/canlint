#include <algorithm>
#include <fstream>
#include <iostream>
#include <iterator>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "cli/args.h"
#include "dbc/parser.h"
#include "dbc/validator.h"
#include "diagnostics.h"
#include "report/json_report.h"

namespace {

std::optional<std::string> read_file(const std::string& path) {
  std::ifstream in(path, std::ios::binary);
  if (!in) return std::nullopt;
  return std::string(std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>());
}

int run_lint(const CliOptions& opts, bool json_output) {
  const std::optional<std::string> text = read_file(opts.dbc_path);
  if (!text.has_value()) {
    std::cerr << "canlint: cannot read '" << opts.dbc_path << "'\n";
    return 2;
  }

  DiagnosticSink parse_diags;
  const dbc::Database db = dbc::parse_database(*text, parse_diags);
  DiagnosticSink rule_diags;
  validate(db, rule_diags);

  std::vector<Diagnostic> diags = parse_diags.all();
  diags.insert(diags.end(), rule_diags.all().begin(), rule_diags.all().end());
  std::stable_sort(diags.begin(), diags.end(), [](const Diagnostic& a, const Diagnostic& b) {
    if (a.line != b.line) return a.line < b.line;
    return a.code < b.code;
  });

  if (json_output) {
    std::cout << to_json(diags, db) << "\n";
  } else {
    for (const Diagnostic& diag : diags) {
      std::cout << opts.dbc_path << ':' << diag.line << ": "
                << (is_warning(diag.code) ? "warning" : "error") << ' ' << diag.code << ' '
                << diag.message << "\n";
    }
  }

  bool has_error = false;
  for (const Diagnostic& diag : diags) {
    if (!is_warning(diag.code)) has_error = true;
  }
  return has_error ? 1 : 0;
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
    // parse_args owns the shared argument shape; --json is lint-only and lint has no third
    // positional argument, so anything else in that slot is a usage error.
    bool json_output = false;
    if (argc > 4) {
      std::cerr << "canlint: lint takes one DBC file and an optional --json\n";
      return 2;
    }
    if (argc == 4) {
      if (std::string_view(argv[3]) != "--json") {
        std::cerr << "canlint: unexpected argument '" << argv[3] << "'\n";
        return 2;
      }
      json_output = true;
    }
    return run_lint(*opts, json_output);
  }
  if (opts->command == "decode") {
    return run_decode(*opts);
  }
  if (opts->command == "bench") {
    return run_bench(*opts);
  }
  return 2;
}
