#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <string_view>

#include "frame.h"

// Shared by the two log readers. Not part of logreader.h: the public interface stays the pinned
// one, while both formats validate hex/decimal fields through this single definition.
namespace logreader_detail {

// Classic CAN carries at most 8 bytes and CAN FD at most 64, so 64 bounds every accepted line.
constexpr std::size_t kMaxPayload = 64;

// A fully validated line. The caller copies it into the frame only after parsing succeeded, which
// is what keeps the frame unchanged on a skipped line.
struct ParsedFrame {
  uint64_t timestamp_us = 0;
  uint32_t id = 0;
  std::size_t size = 0;
  std::array<uint8_t, kMaxPayload> data{};
};

// Copies a validated line into the caller's frame, replacing any previous payload.
inline void apply(const ParsedFrame& parsed, Frame& frame) {
  frame.timestamp_us = parsed.timestamp_us;
  frame.id = parsed.id;
  frame.data.assign(parsed.data.begin(), parsed.data.begin() + parsed.size);
}

// Value of one hex digit, or -1 when the character is not a hex digit.
inline int hex_digit(char c) {
  if (c >= '0' && c <= '9') return c - '0';
  if (c >= 'a' && c <= 'f') return c - 'a' + 10;
  if (c >= 'A' && c <= 'F') return c - 'A' + 10;
  return -1;
}

// Decimal digits only, at least one. Returns false on an empty field or on uint64 overflow.
inline bool parse_decimal(std::string_view text, uint64_t& out) {
  if (text.empty()) return false;
  uint64_t value = 0;
  for (char c : text) {
    if (c < '0' || c > '9') return false;
    const uint64_t digit = static_cast<uint64_t>(c - '0');
    if (value > (std::numeric_limits<uint64_t>::max() - digit) / 10) return false;
    value = value * 10 + digit;
  }
  out = value;
  return true;
}

// Hex byte pairs, empty allowed (a zero-length payload). Odd digit counts and payloads longer
// than kMaxPayload bytes are rejected.
inline bool parse_hex_bytes(std::string_view text, std::array<uint8_t, kMaxPayload>& out,
                            std::size_t& size) {
  if (text.empty()) {
    size = 0;
    return true;
  }
  if (text.size() % 2 != 0 || text.size() / 2 > kMaxPayload) return false;
  for (std::size_t i = 0; i < text.size(); i += 2) {
    const int high = hex_digit(text[i]);
    const int low = hex_digit(text[i + 1]);
    if (high < 0 || low < 0) return false;
    out[i / 2] = static_cast<uint8_t>(high * 16 + low);
  }
  size = text.size() / 2;
  return true;
}

// 1-8 hex digits: an 11-bit identifier padded to three digits, or a 29-bit one padded to eight.
inline bool parse_hex_id(std::string_view text, uint32_t& out) {
  if (text.empty() || text.size() > 8) return false;
  uint32_t value = 0;
  for (char c : text) {
    const int digit = hex_digit(c);
    if (digit < 0) return false;
    value = static_cast<uint32_t>(value * 16 + static_cast<uint32_t>(digit));
  }
  out = value;
  return true;
}

}  // namespace logreader_detail
