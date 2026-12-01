#include "dbc/physical.h"

#include <bit>
#include <cstdint>

#include "dbc/bitcodec.h"

namespace dbc {
namespace {

// Two's-complement extension: XOR with the sign bit then subtract it, which fills the upper bits
// without ever shifting by 64.
uint64_t sign_extend(uint64_t raw, int size) {
  if (size <= 0 || size >= 64) return raw;
  const uint64_t sign = uint64_t{1} << (size - 1);
  return (raw ^ sign) - sign;
}

}  // namespace

double to_physical(const Signal& sig, uint64_t raw) {
  double value = 0.0;
  if (sig.valtype == 1) {
    value = static_cast<double>(std::bit_cast<float>(static_cast<uint32_t>(raw)));
  } else if (sig.valtype == 2) {
    value = std::bit_cast<double>(raw);
  } else if (sig.is_signed) {
    // size == 64 already is the full pattern; sign_extend leaves it alone and the C++20 conversion
    // to int64_t is two's complement.
    value = static_cast<double>(static_cast<int64_t>(sign_extend(raw, static_cast<int>(sig.size))));
  } else {
    value = static_cast<double>(raw);
  }
  // No clamp to minimum/maximum and no NaN/inf special case: those are decode policy, not
  // conversion.
  return value * sig.factor + sig.offset;
}

std::optional<double> decode_signal(const Signal& sig, std::span<const uint8_t> payload) {
  const std::optional<uint64_t> raw = extract_raw(sig, payload);
  if (!raw.has_value()) return std::nullopt;
  if (sig.valtype == 1 && sig.size != 32) return std::nullopt;
  if (sig.valtype == 2 && sig.size != 64) return std::nullopt;
  return to_physical(sig, *raw);
}

}  // namespace dbc
