#include "dbc/mux.h"

#include <cstdint>
#include <optional>

#include "dbc/bitcodec.h"

namespace dbc {

std::vector<const Signal*> active_signals(const Message& msg, std::span<const uint8_t> payload) {
  const Signal* multiplexor = nullptr;
  for (const Signal& sig : msg.signals) {
    if (sig.is_multiplexor) {
      multiplexor = &sig;
      break;
    }
  }

  std::vector<const Signal*> active;
  active.reserve(msg.signals.size());

  // No multiplexor: nothing is tagged, so the payload carries every signal.
  if (multiplexor == nullptr) {
    for (const Signal& sig : msg.signals) active.push_back(&sig);
    return active;
  }

  // Decoded once, not per signal. nullopt means the selector is not in the payload and cannot
  // select any branch.
  const std::optional<uint64_t> selector = extract_raw(*multiplexor, payload);
  for (const Signal& sig : msg.signals) {
    if (sig.is_multiplexor || sig.mux_value < 0) {
      active.push_back(&sig);
    } else if (selector.has_value() &&
               static_cast<int64_t>(*selector) == static_cast<int64_t>(sig.mux_value)) {
      active.push_back(&sig);
    }
  }
  return active;
}

}  // namespace dbc
