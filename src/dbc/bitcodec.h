#pragma once

#include <cstdint>
#include <optional>
#include <span>

#include "dbc/ast.h"

namespace dbc {

// Raw bits of one signal, read in the signal's own bit order (see occupied_bits).
// A signed signal keeps its two's-complement pattern; sign extension and scaling are the
// caller's job.
// Returns nullopt when size is 0 or > 64, or when the signal does not fit in the payload.
std::optional<uint64_t> extract_raw(const Signal& sig, std::span<const uint8_t> payload);

}  // namespace dbc
