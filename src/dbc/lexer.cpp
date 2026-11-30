#include "dbc/lexer.h"

#include <utility>

namespace {

bool is_digit(char c) { return c >= '0' && c <= '9'; }

bool is_ident_start(char c) { return (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || c == '_'; }

bool is_ident_char(char c) { return is_ident_start(c) || is_digit(c); }

// A leading '-' belongs to the number only when a digit or '.' follows, so the symbol '-'
// stays available.
bool starts_number(char c, char next) {
  return is_digit(c) || ((c == '-' || c == '.') && is_digit(next));
}

}  // namespace

Lexer::Lexer(std::string_view src) : src_(src) {}

Token Lexer::next() {
  // Skip whitespace and // comments. The newline ending a comment is consumed here so
  // line_ advances in exactly one place.
  while (pos_ < src_.size()) {
    const char c = src_[pos_];
    if (c == '\n') {
      ++line_;
      ++pos_;
    } else if (c == ' ' || c == '\t' || c == '\r') {
      ++pos_;
    } else if (c == '/' && pos_ + 1 < src_.size() && src_[pos_ + 1] == '/') {
      pos_ += 2;
      while (pos_ < src_.size() && src_[pos_] != '\n') ++pos_;
    } else {
      break;
    }
  }
  if (pos_ >= src_.size()) return Token{TokKind::End, std::string{}, line_};

  const std::size_t start = pos_;
  const int line = line_;
  const char c = src_[pos_];
  const char next = pos_ + 1 < src_.size() ? src_[pos_ + 1] : '\0';

  if (c == '"') {
    ++pos_;
    std::string text;
    while (pos_ < src_.size() && src_[pos_] != '"') {
      if (src_[pos_] == '\\' && pos_ + 1 < src_.size()) {
        text.push_back(src_[pos_]);
        ++pos_;
      }
      if (src_[pos_] == '\n') ++line_;
      text.push_back(src_[pos_]);
      ++pos_;
    }
    if (pos_ < src_.size()) ++pos_;  // closing quote; unterminated strings just stop at EOF
    return Token{TokKind::String, std::move(text), line};
  }

  if (starts_number(c, next)) {
    if (c == '-') ++pos_;
    while (pos_ < src_.size() && is_digit(src_[pos_])) ++pos_;
    if (pos_ + 1 < src_.size() && src_[pos_] == '.' && is_digit(src_[pos_ + 1])) {
      ++pos_;
      while (pos_ < src_.size() && is_digit(src_[pos_])) ++pos_;
    }
    if (pos_ < src_.size() && (src_[pos_] == 'e' || src_[pos_] == 'E')) {
      std::size_t probe = pos_ + 1;
      if (probe < src_.size() && (src_[probe] == '+' || src_[probe] == '-')) ++probe;
      if (probe < src_.size() && is_digit(src_[probe])) {
        pos_ = probe;
        while (pos_ < src_.size() && is_digit(src_[pos_])) ++pos_;
      }
    }
    return Token{TokKind::Number, std::string(src_.substr(start, pos_ - start)), line};
  }

  if (is_ident_start(c)) {
    ++pos_;
    while (pos_ < src_.size() && is_ident_char(src_[pos_])) ++pos_;
    return Token{TokKind::Identifier, std::string(src_.substr(start, pos_ - start)), line};
  }

  // Any other character is a one-character symbol; consuming it guarantees progress.
  ++pos_;
  return Token{TokKind::Symbol, std::string(1, c), line};
}
