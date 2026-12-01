#include "report/json_report.h"

#include <cstddef>
#include <string>
#include <string_view>
#include <vector>

namespace {

// JSON string literal. Control characters cannot appear in a message today, but a DBC name or
// unit is copied from the file, so escaping must not assume printable input.
std::string quoted(std::string_view text) {
  static constexpr char kHex[] = "0123456789abcdef";
  std::string out = "\"";
  for (const char c : text) {
    switch (c) {
      case '"': out += "\\\""; break;
      case '\\': out += "\\\\"; break;
      case '\n': out += "\\n"; break;
      case '\r': out += "\\r"; break;
      case '\t': out += "\\t"; break;
      default:
        if (static_cast<unsigned char>(c) < 0x20) {
          out += "\\u00";
          out += kHex[(static_cast<unsigned char>(c) >> 4) & 0xF];
          out += kHex[static_cast<unsigned char>(c) & 0xF];
        } else {
          out += c;
        }
    }
  }
  out += '"';
  return out;
}

}  // namespace

std::string to_json(const std::vector<Diagnostic>& diags, const dbc::Database& db) {
  std::size_t signal_count = 0;
  for (const dbc::Message& message : db.messages) signal_count += message.signals.size();

  std::string out = "{\"messages\":" + std::to_string(db.messages.size()) +
                    ",\"signals\":" + std::to_string(signal_count) + ",\"diagnostics\":[";
  for (std::size_t i = 0; i < diags.size(); ++i) {
    if (i != 0) out += ',';
    const Diagnostic& diag = diags[i];
    out += "{\"code\":" + quoted(diag.code) +
           ",\"severity\":" + quoted(is_warning(diag.code) ? "warning" : "error") +
           ",\"line\":" + std::to_string(diag.line) + ",\"message\":" + quoted(diag.message) + "}";
  }
  out += "]}";
  return out;
}
