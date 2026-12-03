#include "dbc/validator.h"

#include <array>
#include <bitset>
#include <cstddef>
#include <cstdint>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <vector>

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
constexpr const char* kUnreachableMuxValue = "DBC0011";
constexpr const char* kNarrowValtype = "DBC0012";

// A CAN FD payload is at most 64 bytes, so 512 bits cover every frame the rules accept.
constexpr std::size_t kOccupancyBits = 512;

void signal_diagnostic(DiagnosticSink& sink, const char* code, const dbc::Message& message,
                       const dbc::Signal& signal, const std::string& detail) {
  sink.warn(code, "message '" + message.name + "', signal '" + signal.name + "' " + detail,
            signal.line);
}

void validate_signals(const dbc::Message& message, DiagnosticSink& sink) {
  const uint64_t payload_bits = static_cast<uint64_t>(message.length) * 8;
  // Bits occupied by untagged signals, and per bit the mux values that claim it.
  std::bitset<kOccupancyBits> untagged_bits;
  std::array<std::vector<int>, kOccupancyBits> muxed_bits;
  std::unordered_set<std::string> names;
  bool has_multiplexor = false;
  bool has_muxed = false;
  const dbc::Signal* multiplexor = nullptr;
  for (const dbc::Signal& signal : message.signals) {
    if (signal.is_multiplexor) {
      multiplexor = &signal;
      break;
    }
  }

  for (const dbc::Signal& signal : message.signals) {
    if (!names.insert(signal.name).second) {
      signal_diagnostic(sink, kDuplicateSignal, message, signal,
                        "reuses the name of an earlier signal");
    }
    if (signal.is_multiplexor) has_multiplexor = true;
    if (signal.mux_value >= 0) {
      has_muxed = true;
      // A mux value is a branch selector, so many signals may share it. Only a value the
      // multiplexor cannot carry is a defect. Without a multiplexor, DBC0005 already warns.
      if (multiplexor != nullptr && multiplexor->size > 0 && multiplexor->size <= 32) {
        const uint64_t width = multiplexor->size;
        const uint64_t value = static_cast<uint64_t>(signal.mux_value);
        if (value >= (uint64_t{1} << width)) {
          signal_diagnostic(sink, kUnreachableMuxValue, message, signal,
                            "has mux value " + std::to_string(signal.mux_value) +
                                " but the multiplexor '" + multiplexor->name + "' is only " +
                                std::to_string(width) + " bit(s) wide");
        }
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

    // The guards below keep every bit index inside the occupancy set: size 0 has no bits, a
    // signal wider than 64 bits is rejected, and the start-bit bound only exists for Classic CAN.
    // A CAN FD frame (more than 8 bytes) may legally place a signal at bit 300.
    if (signal.size == 0) {
      signal_diagnostic(sink, kZeroSize, message, signal, "has size 0");
      continue;
    }
    const bool start_out_of_range = message.length <= 8 && signal.start_bit > 63;
    const bool size_out_of_range = signal.size > 64;
    if (start_out_of_range || size_out_of_range) {
      std::string detail;
      if (start_out_of_range) {
        detail = "has start bit " + std::to_string(signal.start_bit) + " in a frame of " +
                 std::to_string(message.length) + " bytes; the maximum start bit is 63";
      }
      if (size_out_of_range) {
        if (!detail.empty()) detail += " and ";
        detail += "has size " + std::to_string(signal.size) + "; the maximum is 64 bits";
      }
      signal_diagnostic(sink, kOutOfRange, message, signal, detail);
      continue;
    }

    bool overlaps = false;
    bool beyond = false;
    for (const int64_t bit : occupied_bits(signal)) {
      const uint64_t index = static_cast<uint64_t>(bit);
      if (index >= payload_bits) {
        beyond = true;
        continue;
      }
      // A message longer than 64 bytes is already DBC0009; there is no room to track its bits,
      // and it cannot be decoded anyway.
      if (index >= kOccupancyBits) continue;
      const auto slot = static_cast<std::size_t>(index);
      const bool taken_by_untagged = untagged_bits.test(slot);
      const std::vector<int>& takers = muxed_bits[slot];
      if (signal.mux_value < 0) {
        // A signal with no mux tag is present in every frame, so any occupant collides.
        if (taken_by_untagged || !takers.empty()) overlaps = true;
        untagged_bits.set(slot);
      } else {
        // Same multiplexor, different mux value: the two signals are never in the same frame.
        if (taken_by_untagged) {
          overlaps = true;
        } else {
          for (const int value : takers) {
            if (value == signal.mux_value) {
              overlaps = true;
              break;
            }
          }
        }
        muxed_bits[slot].push_back(signal.mux_value);
      }
    }
    if (beyond) {
      signal_diagnostic(sink, kBeyondPayload, message, signal,
                        "extends past the " + std::to_string(message.length) + "-byte payload");
    }
    if (overlaps) {
      signal_diagnostic(sink, kOverlap, message, signal,
                        "overlaps an earlier signal in the same frame");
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
