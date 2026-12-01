#pragma once

#include <cstdint>
#include <span>
#include <vector>

#include "dbc/ast.h"

namespace dbc {

// Signals of msg that the payload actually carries, in the message's own order.
// A multiplexed signal is active only when the multiplexor signal's raw value equals its
// mux_value; the multiplexor itself and every untagged signal are always active. A message
// without a multiplexor is fully active. When the selector does not fit in the payload nothing
// can be selected, so only the multiplexor and the untagged signals remain.
std::vector<const Signal*> active_signals(const Message& msg, std::span<const uint8_t> payload);

}  // namespace dbc
