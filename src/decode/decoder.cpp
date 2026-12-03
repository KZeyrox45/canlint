#include "decode/decoder.h"

#include <cmath>
#include <cstdint>
#include <cstdio>
#include <locale>
#include <optional>
#include <span>
#include <string>
#include <vector>

#include "dbc/mux.h"
#include "dbc/physical.h"

namespace {

// JSON strings only need quotes, backslashes and control characters escaped; everything else
// (including UTF-8) is written through unchanged.
void write_escaped(std::ostream& out, const std::string& text) {
  for (const char c : text) {
    const unsigned char byte = static_cast<unsigned char>(c);
    if (c == '"') {
      out << "\\\"";
    } else if (c == '\\') {
      out << "\\\\";
    } else if (byte < 0x20) {
      char escape[7];
      std::snprintf(escape, sizeof escape, "\\u%04X", static_cast<unsigned>(byte));
      out << escape;
    } else {
      out << c;
    }
  }
}

// %.17g round-trips every double; std::to_chars would be equivalent but the pinned output
// contract names snprintf.
void write_number(std::ostream& out, double value) {
  char buffer[32];
  std::snprintf(buffer, sizeof buffer, "%.17g", value);
  out << buffer;
}

}  // namespace

namespace {

// The DBC stores the extended-frame flag in bit 31 of BO_ ids, while a candump line logs only the
// 29-bit id. Matching on the 29-bit value lets a real log find a flagged message.
constexpr uint32_t kIdMask = 0x7FFFFFFFu;

}  // namespace

Decoder::Decoder(const dbc::Database& db) {
  by_id_.reserve(db.messages.size());
  // A duplicated id is a validator error; until then the first definition wins.
  for (const dbc::Message& message : db.messages)
    by_id_.try_emplace(message.id & kIdMask, &message);
}

void Decoder::decode(const Frame& frame, std::ostream& out) {
  const auto message = by_id_.find(frame.id & kIdMask);
  if (message == by_id_.end()) {
    ++unknown_ids_;
    return;
  }

  // A comma-decimal locale would turn 12.5 into 12,5 and break the JSON line.
  if (out.getloc() != std::locale::classic()) out.imbue(std::locale::classic());

  const std::span<const uint8_t> payload(frame.data);
  const std::vector<const dbc::Signal*> signals = dbc::active_signals(*message->second, payload);

  out << "{\"t\":" << frame.timestamp_us << ",\"id\":" << frame.id << ",\"msg\":\"";
  write_escaped(out, message->second->name);
  out << "\",\"sig\":{";
  bool first = true;
  for (const dbc::Signal* signal : signals) {
    const std::optional<double> value = dbc::decode_signal(*signal, payload);
    if (!value.has_value() || !std::isfinite(*value)) continue;
    if (!first) out << ',';
    first = false;
    out << '"';
    write_escaped(out, signal->name);
    out << "\":";
    write_number(out, *value);
  }
  out << "}}\n";
}

uint64_t Decoder::unknown_ids() const { return unknown_ids_; }
