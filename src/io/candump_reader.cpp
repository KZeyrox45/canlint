#include <algorithm>
#include <cstdint>
#include <istream>
#include <limits>
#include <memory>
#include <optional>
#include <string>
#include <string_view>

#include "io/line_parse.h"
#include "io/logreader.h"

namespace {

using logreader_detail::ParsedFrame;

// "(1700000000.123456) can0 1A2#DEADBEEF"
std::optional<ParsedFrame> parse_line(std::string_view line) {
  if (line.size() < 2 || line.front() != '(') return std::nullopt;

  const std::size_t close = line.find(')');
  if (close == std::string_view::npos) return std::nullopt;

  const std::string_view stamp = line.substr(1, close - 1);
  const std::size_t dot = stamp.find('.');
  if (dot == std::string_view::npos) return std::nullopt;

  uint64_t seconds = 0;
  if (!logreader_detail::parse_decimal(stamp.substr(0, dot), seconds)) return std::nullopt;

  const std::string_view fraction = stamp.substr(dot + 1);
  // Nanosecond precision cannot be represented, and truncating it would silently move the
  // timestamp, so such a line is counted as malformed instead.
  if (fraction.empty() || fraction.size() > 6) return std::nullopt;
  uint64_t micros = 0;
  if (!logreader_detail::parse_decimal(fraction, micros)) return std::nullopt;
  for (std::size_t digits = fraction.size(); digits < 6; ++digits) micros *= 10;
  if (seconds > (std::numeric_limits<uint64_t>::max() - micros) / 1000000) return std::nullopt;

  // Exactly one space around the interface name; the name itself is ignored.
  std::size_t pos = close + 1;
  if (pos >= line.size() || line[pos] != ' ') return std::nullopt;
  const std::size_t iface_begin = ++pos;
  const std::size_t iface_end = line.find(' ', iface_begin);
  if (iface_end == std::string_view::npos || iface_end == iface_begin) return std::nullopt;
  pos = iface_end + 1;

  const std::string_view frame = line.substr(pos);
  const std::size_t hash = frame.find('#');
  if (hash == std::string_view::npos) return std::nullopt;

  ParsedFrame out;
  if (!logreader_detail::parse_hex_id(frame.substr(0, hash), out.id)) return std::nullopt;

  // "#R" is a remote frame: it requests data and carries none, so it yields no Frame.
  const std::string_view payload = frame.substr(hash + 1);
  if (payload.empty() || payload == "R" || payload == "r") return std::nullopt;
  if (!logreader_detail::parse_hex_bytes(payload, out.data, out.size)) return std::nullopt;

  out.timestamp_us = seconds * 1000000 + micros;
  return out;
}

class CandumpReader final : public LogReader {
 public:
  explicit CandumpReader(std::istream& in) : in_(in) {}

  bool next(Frame& frame) override {
    while (std::getline(in_, line_)) {
      if (!line_.empty() && line_.back() == '\r') line_.pop_back();
      const std::optional<ParsedFrame> parsed = parse_line(line_);
      if (!parsed.has_value()) {
        ++skipped_;
        continue;
      }
      frame.timestamp_us = parsed->timestamp_us;
      frame.id = parsed->id;
      frame.data.resize(parsed->size);
      std::copy_n(parsed->data.begin(), parsed->size, frame.data.begin());
      return true;
    }
    return false;
  }

  uint64_t skipped_lines() const override { return skipped_; }

 private:
  std::istream& in_;
  std::string line_;
  uint64_t skipped_ = 0;
};

}  // namespace

std::unique_ptr<LogReader> open_candump(std::istream& in) {
  return std::make_unique<CandumpReader>(in);
}
