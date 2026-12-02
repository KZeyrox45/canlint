#include <algorithm>
#include <cstdio>
#include <fstream>
#include <iostream>
#include <iterator>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "bench/bench.h"
#include "cli/args.h"
#include "dbc/parser.h"
#include "dbc/validator.h"
#include "decode/decoder.h"
#include "diagnostics.h"
#include "io/logreader.h"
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
  if (!dbc::has_messages(db)) {
    std::cerr << "error: no messages in " << opts.dbc_path << "\n";
    return 1;
  }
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

int run_decode(const CliOptions& opts) {
  if (opts.log_path.empty()) {
    std::cerr << "canlint: decode needs a DBC file and a log file\n";
    return 2;
  }

  const std::optional<std::string> text = read_file(opts.dbc_path);
  if (!text.has_value()) {
    std::cerr << "canlint: cannot read '" << opts.dbc_path << "'\n";
    return 2;
  }

  DiagnosticSink parse_diags;
  const dbc::Database db = dbc::parse_database(*text, parse_diags);
  bool parse_failed = false;
  for (const Diagnostic& diag : parse_diags.all()) {
    if (is_warning(diag.code)) continue;
    std::cerr << opts.dbc_path << ':' << diag.line << ": error " << diag.code << ' ' << diag.message
              << "\n";
    parse_failed = true;
  }
  if (parse_failed) return 1;
  if (!dbc::has_messages(db)) {
    std::cerr << "error: no messages in " << opts.dbc_path << "\n";
    return 1;
  }

  std::ifstream log(opts.log_path, std::ios::binary);
  if (!log) {
    std::cerr << "canlint: cannot read '" << opts.log_path << "'\n";
    return 2;
  }
  const std::string_view log_path = opts.log_path;
  const std::unique_ptr<LogReader> reader =
      log_path.ends_with(".csv") ? open_csv(log) : open_candump(log);

  Decoder decoder(db);
  Frame frame;
  uint64_t frames = 0;
  while (reader->next(frame)) {
    decoder.decode(frame, std::cout);
    ++frames;
  }
  std::cout.flush();
  std::cerr << "decoded " << frames << " frames, " << reader->skipped_lines() << " skipped lines, "
            << decoder.unknown_ids() << " unknown ids\n";
  return 0;
}

int run_bench_command(const CliOptions& opts) {
  const std::optional<std::string> text = read_file(opts.dbc_path);
  if (!text.has_value()) {
    std::cerr << "canlint: cannot read '" << opts.dbc_path << "'\n";
    return 2;
  }

  DiagnosticSink parse_diags;
  const dbc::Database db = dbc::parse_database(*text, parse_diags);
  if (!dbc::has_messages(db)) {
    std::cerr << "error: no messages in " << opts.dbc_path << "\n";
    return 1;
  }

  const BenchResult result = run_bench(db, opts.frames);
  const double seconds = result.frames_per_second > 0.0
                             ? static_cast<double>(result.frames) / result.frames_per_second
                             : 0.0;
  char line[160];
  std::snprintf(line, sizeof line,
                "frames=%llu seconds=%.3f frames_per_second=%.1f peak_rss_kb=%llu",
                static_cast<unsigned long long>(result.frames), seconds, result.frames_per_second,
                static_cast<unsigned long long>(result.peak_rss_kb));
  std::cout << line << '\n';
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
    return run_bench_command(*opts);
  }
  return 2;
}
