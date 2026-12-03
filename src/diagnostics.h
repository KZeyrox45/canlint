#pragma once

#include <string>
#include <string_view>
#include <vector>

// A warning raised while reading a file. `code` is stable and meant to be grepped in CI logs;
// `line` is the 1-based line of the token that triggered it.
struct Diagnostic {
  std::string code;
  std::string message;
  int line;
};

// Collects diagnostics for one file. Stages add to it; later stages query by code.
class DiagnosticSink {
 public:
  void warn(std::string code, std::string message, int line);
  bool has_code(std::string_view code) const;
  const std::vector<Diagnostic>& all() const;

 private:
  std::vector<Diagnostic> items_;
};

// DBC0005, DBC0008 and DBC0011 are conformance warnings and DBC0100/DBC0101 are parse notices;
// every other code is an error. The exit code counts errors only, so a parse notice never fails a
// run.
bool is_warning(std::string_view code);
