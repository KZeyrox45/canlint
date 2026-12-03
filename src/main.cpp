#include <algorithm>
#include <cctype>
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

// decode and bench stay at exit 0 so the differential harness can read their output; rule
// diagnostics still go to stderr in the same text format lint uses.
void report_rule_diagnostics(const std::string& path, const dbc::Database& db) {
  DiagnosticSink diags;
  validate(db, diags);
  for (const Diagnostic& diag : diags.all()) {
    std::cerr << path << ':' << diag.line << ": " << (is_warning(diag.code) ? "warning" : "error")
              << ' ' << diag.code << ' ' << diag.message << "\n";
  }
}

// The suffix check is case-insensitive so a log named LOG.CSV is still read as CSV.
bool has_csv_suffix(std::string_view path) {
  constexpr std::string_view suffix = ".csv";
  if (path.size() < suffix.size()) return false;
  const std::string_view tail = path.substr(path.size() - suffix.size());
  for (std::size_t i = 0; i < suffix.size(); ++i) {
    if (std::tolower(static_cast<unsigned char>(tail[i])) != suffix[i]) return false;
  }
  return true;
}

int run_lint(const CliOptions& opts, bool json_output) {
  const std::optional<std::string> text = read_file(opts.dbc_path);
  if (!text.has_value()) {
    std::cerr << "canlint: cannot read '" << opts.dbc_path << "'\n";
    return 2;
  }

  DiagnosticSink parse_diags;
  const dbc::Database db = dbc::parse_database(*text, parse_diags);
  const bool has_messages = dbc::has_messages(db);
  if (!has_messages) {
    std::cerr << "error: no messages in " << opts.dbc_path << "\n";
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

  bool has_error = !has_messages;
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
  if (!dbc::has_messages(db)) {
    std::cerr << "error: no messages in " << opts.dbc_path << "\n";
    return 1;
  }
  report_rule_diagnostics(opts.dbc_path, db);

  std::ifstream log(opts.log_path, std::ios::binary);
  if (!log) {
    std::cerr << "canlint: cannot read '" << opts.log_path << "'\n";
    return 2;
  }
  const std::string_view log_path = opts.log_path;
  const std::unique_ptr<LogReader> reader =
      has_csv_suffix(log_path) ? open_csv(log) : open_candump(log);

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
  report_rule_diagnostics(opts.dbc_path, db);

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
  return run_bench_command(*opts);
}
