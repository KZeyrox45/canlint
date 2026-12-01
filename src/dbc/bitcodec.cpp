#include "dbc/bitcodec.h"

#include <cstddef>
#include <cstdint>
#include <vector>

#include "dbc/bits.h"

namespace dbc {
namespace {

// Reading one bit never goes out of bounds: the caller proves the whole signal fits first.
uint64_t bit_at(std::span<const uint8_t> payload, std::size_t bit) {
  return (payload[bit / 8] >> (bit % 8)) & 1u;
}

}  // namespace

std::optional<uint64_t> extract_raw(const Signal& sig, std::span<const uint8_t> payload) {
  if (sig.size == 0 || sig.size > 64) return std::nullopt;

  const std::vector<int> bits = occupied_bits(sig);
  // Both traversals are monotonic, so the first and last bit bound all the others: no bit can
  // leave the payload without one of these two leaving it.
  const std::size_t total_bits = payload.size() * 8;
  if (static_cast<std::size_t>(bits.front()) >= total_bits ||
      static_cast<std::size_t>(bits.back()) >= total_bits) {
    return std::nullopt;
  }

  uint64_t value = 0;
  if (sig.little_endian) {
    for (std::size_t i = 0; i < bits.size(); ++i) {
      value |= bit_at(payload, static_cast<std::size_t>(bits[i])) << i;
    }
  } else {
    // First bit read is the MSB, so each new bit shifts the accumulator left.
    for (int bit : bits) value = (value << 1) | bit_at(payload, static_cast<std::size_t>(bit));
  }
  return value;
}

}  // namespace dbc
