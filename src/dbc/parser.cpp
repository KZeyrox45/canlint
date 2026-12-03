#include "dbc/parser.h"

#include <charconv>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <string>
#include <string_view>
#include <system_error>
#include <utility>

#include "dbc/lexer.h"

namespace dbc {
namespace {

// Codes are part of the output contract; do not renumber.
constexpr const char* kSkipped = "DBC0100";
constexpr const char* kUnknownValtype = "DBC0101";

bool is_word(const Token& token, std::string_view text) {
  return token.kind == TokKind::Identifier && token.text == text;
}

bool parse_uint(const std::string& text, uint32_t& out) {
  const char* const begin = text.data();
  const char* const end = begin + text.size();
  const auto result = std::from_chars(begin, end, out);
  return result.ec == std::errc() && result.ptr == end;
}

bool parse_int(std::string_view text, int& out) {
  const char* const begin = text.data();
  const char* const end = begin + text.size();
  const auto result = std::from_chars(begin, end, out);
  return result.ec == std::errc() && result.ptr == end;
}

// strtod rather than from_chars: floating-point from_chars is still missing from some
// standard libraries the project builds against.
bool parse_double(const std::string& text, double& out) {
  const char* const begin = text.c_str();
  char* end = nullptr;
  out = std::strtod(begin, &end);
  return end == begin + text.size();
}

// `m2` marks a signal multiplexed by value 2; `M` alone is handled separately.
bool is_mux_value(const Token& token) {
  if (token.kind != TokKind::Identifier || token.text.size() < 2 || token.text[0] != 'm') {
    return false;
  }
  for (std::size_t i = 1; i < token.text.size(); ++i) {
    if (token.text[i] < '0' || token.text[i] > '9') return false;
  }
  return true;
}

// One-token lookahead over the lexer. The lexer has no newline token, so every production ends
// when the line of the current token changes; that is also how unknown sections are skipped.
class Parser {
 public:
  Parser(std::string_view src, DiagnosticSink& diags)
      : lexer_(src), diags_(diags), cur_(lexer_.next()) {}

  Database parse() {
    Database db;
    while (cur_.kind != TokKind::End) {
      if (is_word(cur_, "BO_")) {
        parse_message(db);
      } else if (is_word(cur_, "VERSION")) {
        parse_version(db);
      } else if (is_word(cur_, "NS_")) {
        warn(kSkipped, "skipping unsupported section 'NS_'", cur_.line);
        skip_ns_block();
      } else if (is_word(cur_, "SIG_VALTYPE_")) {
        parse_sig_valtype(db);
      } else if (is_word(cur_, "VAL_")) {
        parse_value_table(db);
      } else {
        warn(kSkipped, "skipping unsupported section '" + cur_.text + "'", cur_.line);
        skip_line();
      }
    }
    return db;
  }

 private:
  void advance() { cur_ = lexer_.next(); }

  void warn(std::string_view code, std::string message, int line) {
    diags_.warn(std::string(code), std::move(message), line);
  }

  // Consumes the rest of `line`; a token on a later line is left for the caller.
  void skip_rest_of_line(int line) {
    while (cur_.kind != TokKind::End && cur_.line == line) advance();
  }

  void skip_line() { skip_rest_of_line(cur_.line); }

  // The NS_ block lists every keyword the producer supports, one per line and indented. Skipping
  // it line by line would turn each listed VAL_/SIG_VALTYPE_ into a bogus DBC0100, so consume the
  // whole block: it ends at a blank line or at the next top-level section. The lexer has no
  // column, so BS_/BU_/BO_ are the column-0 starts used as the marker.
  void skip_ns_block() {
    int last_line = cur_.line;
    advance();  // NS_
    while (cur_.kind != TokKind::End) {
      if (cur_.line > last_line + 1) return;
      if (cur_.line != last_line &&
          (is_word(cur_, "BS_") || is_word(cur_, "BU_") || is_word(cur_, "BO_"))) {
        return;
      }
      last_line = cur_.line;
      advance();
    }
  }

  // Recovery for a line whose shape does not match the grammar. DBC0100 covers every skipped
  // line because the parser has no second structural code to spend.
  void skip_malformed(std::string_view what, int line) {
    warn(kSkipped, "malformed " + std::string(what) + " line, skipped", line);
    skip_rest_of_line(line);
  }

  bool take_identifier(std::string& out) {
    if (cur_.kind != TokKind::Identifier) return false;
    out = cur_.text;
    advance();
    return true;
  }

  bool take_uint(uint32_t& out) {
    if (cur_.kind != TokKind::Number || !parse_uint(cur_.text, out)) return false;
    advance();
    return true;
  }

  bool take_symbol(std::string_view symbol) {
    if (cur_.kind != TokKind::Symbol || cur_.text != symbol) return false;
    advance();
    return true;
  }

  // An overflowing literal (1e999) makes strtod return HUGE_VAL and still consume the whole
  // token; such a value is a malformed number, not a usable coefficient.
  bool take_double(double& out) {
    if (cur_.kind != TokKind::Number || !parse_double(cur_.text, out) || !std::isfinite(out)) {
      return false;
    }
    advance();
    return true;
  }

  bool take_byte_order(bool& little_endian) {
    if (cur_.kind != TokKind::Number) return false;
    if (cur_.text == "1") {
      little_endian = true;
    } else if (cur_.text == "0") {
      little_endian = false;
    } else {
      return false;
    }
    advance();
    return true;
  }

  bool take_sign(bool& is_signed) {
    if (cur_.kind != TokKind::Symbol) return false;
    if (cur_.text == "+") {
      is_signed = false;
    } else if (cur_.text == "-") {
      is_signed = true;
    } else {
      return false;
    }
    advance();
    return true;
  }

  void parse_version(Database& db) {
    const int line = cur_.line;
    advance();
    if (cur_.kind == TokKind::String) {
      db.version = cur_.text;
      advance();
    } else {
      warn(kSkipped, "VERSION is missing its quoted string", line);
    }
    skip_rest_of_line(line);
  }

  void parse_message(Database& db) {
    const int line = cur_.line;
    advance();
    Message msg;
    if (!take_uint(msg.id) || !take_identifier(msg.name) || !take_symbol(":") ||
        !take_uint(msg.length) || !take_identifier(msg.sender)) {
      skip_malformed("BO_", line);
      return;
    }
    msg.line = line;
    skip_rest_of_line(line);

    // Signals belong to the message that immediately precedes them.
    while (is_word(cur_, "SG_")) {
      Signal signal;
      if (parse_signal(signal)) msg.signals.push_back(std::move(signal));
    }
    db.messages.push_back(std::move(msg));
  }

  bool parse_signal(Signal& signal) {
    const int line = cur_.line;
    advance();
    if (!take_identifier(signal.name)) {
      skip_malformed("SG_", line);
      return false;
    }

    // Producers disagree on the marker's case; a bare `m` means the same as `M`. `m<number>`
    // stays the multiplexed-value path below.
    if (is_word(cur_, "M") || is_word(cur_, "m")) {
      signal.is_multiplexor = true;
      advance();
    } else if (is_mux_value(cur_)) {
      int value = 0;
      if (parse_int(std::string_view(cur_.text).substr(1), value)) {
        signal.mux_value = value;
        advance();
      }
    }

    uint32_t start = 0;
    uint32_t size = 0;
    bool ok = take_symbol(":") && take_uint(start) && take_symbol("|") && take_uint(size) &&
              take_symbol("@") && take_byte_order(signal.little_endian) &&
              take_sign(signal.is_signed);
    ok = ok && take_symbol("(") && take_double(signal.factor) && take_symbol(",") &&
         take_double(signal.offset) && take_symbol(")");
    ok = ok && take_symbol("[") && take_double(signal.minimum) && take_symbol("|") &&
         take_double(signal.maximum) && take_symbol("]");
    if (ok) {
      if (cur_.kind == TokKind::String) {
        signal.unit = cur_.text;
        advance();
      } else {
        ok = false;
      }
    }
    if (!ok) {
      skip_malformed("SG_", line);
      return false;
    }

    signal.start_bit = start;
    signal.size = size;
    signal.line = line;
    // Receivers are comma-separated. The comma must be consumed here: leaving it unread strands
    // the rest of the line and every following SG_ line of the same message looks like a new
    // top-level section.
    while (cur_.line == line) {
      if (cur_.kind == TokKind::Identifier) {
        signal.receivers.push_back(cur_.text);
        advance();
      } else if (cur_.kind == TokKind::Symbol && cur_.text == ",") {
        advance();
      } else {
        break;
      }
    }
    return true;
  }

  void parse_sig_valtype(Database& db) {
    const int line = cur_.line;
    advance();
    uint32_t id = 0;
    std::string name;
    uint32_t value = 0;
    if (!take_uint(id) || !take_identifier(name) || !take_symbol(":") || !take_uint(value) ||
        (value != 1 && value != 2)) {
      skip_malformed("SIG_VALTYPE_", line);
      return;
    }
    skip_rest_of_line(line);

    for (auto& message : db.messages) {
      if (message.id != id) continue;
      for (auto& signal : message.signals) {
        if (signal.name != name) continue;
        signal.valtype = static_cast<int>(value);
        return;
      }
      warn(kUnknownValtype, "SIG_VALTYPE_ names unknown signal '" + name + "'", line);
      return;
    }
    warn(kUnknownValtype, "SIG_VALTYPE_ names unknown message " + std::to_string(id), line);
  }

  // VAL_ <id> <signal> <value> "<text>" ... ; — the values are not needed yet, but the
  // reference is kept so the validator can check that the message and signal exist.
  void parse_value_table(Database& db) {
    const int line = cur_.line;
    advance();
    ValueTableRef ref;
    ref.line = line;
    if (!take_uint(ref.message_id) || !take_identifier(ref.signal)) {
      skip_malformed("VAL_", line);
      return;
    }
    db.value_table_refs.push_back(std::move(ref));
    skip_rest_of_line(line);
  }

  Lexer lexer_;
  DiagnosticSink& diags_;
  Token cur_;
};

}  // namespace

Database parse_database(std::string_view src, DiagnosticSink& diags) {
  return Parser(src, diags).parse();
}

}  // namespace dbc
