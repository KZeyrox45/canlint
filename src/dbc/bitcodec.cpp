#include "dbc/bitcodec.h"

#include <algorithm>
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

  const std::vector<int64_t> bits = occupied_bits(sig);
  // The codec reads bits in signal order, which is not monotonic for Motorola, so bound the
  // payload check with the real minimum and maximum instead of the first and last entries.
  const std::size_t total_bits = payload.size() * 8;
  const auto [low, high] = std::minmax_element(bits.begin(), bits.end());
  if (*low < 0 || static_cast<std::size_t>(*high) >= total_bits) {
    return std::nullopt;
  }

  uint64_t value = 0;
  if (sig.little_endian) {
    for (std::size_t i = 0; i < bits.size(); ++i) {
      value |= bit_at(payload, static_cast<std::size_t>(bits[i])) << i;
    }
  } else {
    // First bit read is the MSB, so each new bit shifts the accumulator left.
    for (const int64_t bit : bits) {
      value = (value << 1) | bit_at(payload, static_cast<std::size_t>(bit));
    }
  }
  return value;
}

}  // namespace dbc
