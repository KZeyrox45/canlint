#include <algorithm>
#include <cstdint>
#include <istream>
#include <memory>
#include <optional>
#include <string>
#include <string_view>

#include "io/line_parse.h"
#include "io/logreader.h"

namespace {

using logreader_detail::ParsedFrame;

// "1700000000123456,1a2,DEADBEEF"
std::optional<ParsedFrame> parse_row(std::string_view line) {
  const std::size_t first = line.find(',');
  if (first == std::string_view::npos) return std::nullopt;
  const std::size_t second = line.find(',', first + 1);
  if (second == std::string_view::npos) return std::nullopt;
  // Exactly three columns: a fourth comma means the row does not match the header it claims.
  if (line.find(',', second + 1) != std::string_view::npos) return std::nullopt;

  ParsedFrame out;
  if (!logreader_detail::parse_decimal(line.substr(0, first), out.timestamp_us)) {
    return std::nullopt;
  }
  const std::string_view id = line.substr(first + 1, second - first - 1);
  if (!logreader_detail::parse_hex_id(id, out.id)) return std::nullopt;
  if (!logreader_detail::parse_hex_bytes(line.substr(second + 1), out.data, out.size)) {
    return std::nullopt;
  }
  return out;
}

class CsvReader final : public LogReader {
 public:
  explicit CsvReader(std::istream& in) : in_(in) {}

  bool next(Frame& frame) override {
    while (std::getline(in_, line_)) {
      if (!line_.empty() && line_.back() == '\r') line_.pop_back();
      if (!header_seen_) {
        header_seen_ = true;
        // Our own header is metadata, not a malformed row. A header with other names falls
        // through to the row parser and is counted.
        if (line_ == "timestamp_us,id,data_hex") continue;
      }
      const std::optional<ParsedFrame> parsed = parse_row(line_);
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
  bool header_seen_ = false;
  uint64_t skipped_ = 0;
};

}  // namespace

std::unique_ptr<LogReader> open_csv(std::istream& in) { return std::make_unique<CsvReader>(in); }
