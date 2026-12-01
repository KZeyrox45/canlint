#include "diagnostics.h"

#include <utility>

void DiagnosticSink::warn(std::string code, std::string message, int line) {
  items_.push_back(Diagnostic{std::move(code), std::move(message), line});
}

bool DiagnosticSink::has_code(std::string_view code) const {
  for (const auto& item : items_) {
    if (item.code == code) return true;
  }
  return false;
}

const std::vector<Diagnostic>& DiagnosticSink::all() const { return items_; }
