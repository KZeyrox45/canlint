#pragma once

#include <cstdint>
#include <optional>
#include <span>

#include "dbc/ast.h"

namespace dbc {

// Sign-extends `raw` using `sig.size`, then applies factor and offset. The caller guarantees the
// width: validate() has already rejected size 0 and size > 64.
double to_physical(const Signal& sig, uint64_t raw);

// extract_raw, then to_physical. Returns nullopt when extract_raw fails or the valtype width is
// wrong (binary32 needs 32 bits, binary64 needs 64).
std::optional<double> decode_signal(const Signal& sig, std::span<const uint8_t> payload);

}  // namespace dbc
