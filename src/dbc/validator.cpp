#include "dbc/validator.h"

#include <bitset>
#include <cstddef>
#include <cstdint>
#include <string>
#include <unordered_map>
#include <unordered_set>

#include "dbc/bits.h"

namespace {

// Codes are part of the output contract; do not renumber.
constexpr const char* kOverlap = "DBC0001";
constexpr const char* kBeyondPayload = "DBC0002";
constexpr const char* kDuplicateId = "DBC0003";
constexpr const char* kDuplicateSignal = "DBC0004";
constexpr const char* kMuxMismatch = "DBC0005";
constexpr const char* kOutOfRange = "DBC0006";
constexpr const char* kZeroFactor = "DBC0007";
constexpr const char* kUnknownValueTable = "DBC0008";
constexpr const char* kMessageTooLong = "DBC0009";
constexpr const char* kZeroSize = "DBC0010";
constexpr const char* kDuplicateMuxValue = "DBC0011";
constexpr const char* kNarrowValtype = "DBC0012";

// A CAN FD payload is at most 64 bytes, so 512 bits cover every message the rules accept.
constexpr std::size_t kOccupancyBits = 512;

void signal_diagnostic(DiagnosticSink& sink, const char* code, const dbc::Message& message,
                       const dbc::Signal& signal, const std::string& detail) {
  sink.warn(code, "message '" + message.name + "', signal '" + signal.name + "' " + detail,
            signal.line);
}

void validate_signals(const dbc::Message& message, DiagnosticSink& sink) {
  const uint64_t payload_bits = static_cast<uint64_t>(message.length) * 8;
  std::bitset<kOccupancyBits> used;
  std::unordered_set<std::string> names;
  std::unordered_set<int> mux_values;
  bool has_multiplexor = false;
  bool has_muxed = false;

  for (const dbc::Signal& signal : message.signals) {
    if (!names.insert(signal.name).second) {
      signal_diagnostic(sink, kDuplicateSignal, message, signal,
                        "reuses the name of an earlier signal");
    }
    if (signal.is_multiplexor) has_multiplexor = true;
    if (signal.mux_value >= 0) {
      has_muxed = true;
      if (!mux_values.insert(signal.mux_value).second) {
        signal_diagnostic(sink, kDuplicateMuxValue, message, signal,
                          "reuses mux value " + std::to_string(signal.mux_value));
      }
    }
    if (signal.factor == 0.0) {
      signal_diagnostic(sink, kZeroFactor, message, signal, "has factor 0");
    }
    if (signal.valtype != 0 && signal.size != 32 && signal.size != 64) {
      signal_diagnostic(sink, kNarrowValtype, message, signal,
                        "has valtype " + std::to_string(signal.valtype) + " but size " +
                            std::to_string(signal.size) + " (valtype needs 32 or 64 bits)");
    }

    // The two guards below keep every bit index inside the occupancy set: size 0 has no bits,
    // and a signal with size > 64 or start bit > 63 is rejected before it is walked.
    if (signal.size == 0) {
      signal_diagnostic(sink, kZeroSize, message, signal, "has size 0");
      continue;
    }
    if (signal.start_bit > 63 || signal.size > 64) {
      signal_diagnostic(sink, kOutOfRange, message, signal,
                        "has start bit " + std::to_string(signal.start_bit) + " and size " +
                            std::to_string(signal.size) +
                            "; the supported maximum is start bit 63 and size 64");
      continue;
    }

    bool overlaps = false;
    bool beyond = false;
    for (const int bit : occupied_bits(signal)) {
      const uint64_t index = static_cast<uint64_t>(bit);
      if (index >= payload_bits) {
        beyond = true;
        continue;
      }
      if (used.test(index)) overlaps = true;
      used.set(index);
    }
    if (beyond) {
      signal_diagnostic(sink, kBeyondPayload, message, signal,
                        "extends past the " + std::to_string(message.length) + "-byte payload");
    }
    if (overlaps) {
      signal_diagnostic(sink, kOverlap, message, signal,
                        "overlaps an earlier signal in the same message");
    }
  }

  if (has_multiplexor != has_muxed) {
    sink.warn(kMuxMismatch,
              "message '" + message.name + "' " +
                  (has_multiplexor ? "has a multiplexor but no muxed signal"
                                   : "has muxed signals but no multiplexor"),
              message.line);
  }
}

void validate_value_tables(const dbc::Database& db, DiagnosticSink& sink) {
  for (const dbc::ValueTableRef& ref : db.value_table_refs) {
    const dbc::Message* message = nullptr;
    for (const dbc::Message& candidate : db.messages) {
      if (candidate.id == ref.message_id) {
        message = &candidate;
        break;
      }
    }
    if (message == nullptr) {
      sink.warn(kUnknownValueTable,
                "VAL_ references unknown message " + std::to_string(ref.message_id), ref.line);
      continue;
    }
    bool found = false;
    for (const dbc::Signal& signal : message->signals) {
      if (signal.name == ref.signal) {
        found = true;
        break;
      }
    }
    if (!found) {
      sink.warn(kUnknownValueTable,
                "VAL_ references unknown signal '" + ref.signal + "' in message " +
                    std::to_string(ref.message_id),
                ref.line);
    }
  }
}

}  // namespace

void validate(const dbc::Database& db, DiagnosticSink& sink) {
  std::unordered_map<uint32_t, std::string> first_name_by_id;
  for (const dbc::Message& message : db.messages) {
    const auto [existing, inserted] = first_name_by_id.emplace(message.id, message.name);
    if (!inserted) {
      sink.warn(kDuplicateId,
                "message '" + message.name + "' repeats id " + std::to_string(message.id) +
                    " already used by '" + existing->second + "'",
                message.line);
    }
    if (message.length > 64) {
      sink.warn(kMessageTooLong,
                "message '" + message.name + "' has length " + std::to_string(message.length) +
                    " (maximum 64 bytes)",
                message.line);
    }
    validate_signals(message, sink);
  }
  validate_value_tables(db, sink);
}
