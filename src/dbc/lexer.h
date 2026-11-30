#pragma once

#include <cstddef>
#include <string>
#include <string_view>

enum class TokKind { Identifier, Number, String, Symbol, End };

struct Token {
  TokKind kind;
  std::string text;
  int line;
};

// Hand-written single-pass tokenizer for DBC source. `next()` returns End forever at EOF.
class Lexer {
 public:
  explicit Lexer(std::string_view src);

  Token next();

 private:
  std::string_view src_;
  std::size_t pos_ = 0;
  int line_ = 1;
};
