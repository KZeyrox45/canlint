#include "dbc/bits.h"

#include <cstdint>

std::vector<int64_t> occupied_bits(const dbc::Signal& s) {
  std::vector<int64_t> bits;
  if (s.size == 0) return bits;

  bits.reserve(s.size);
  int64_t bit = static_cast<int64_t>(s.start_bit);
  bits.push_back(bit);
  for (uint32_t i = 1; i < s.size; ++i) {
    if (s.little_endian) {
      ++bit;
    } else {
      // Bit 0 of a byte is followed by bit 7 of the next byte; every other bit is bit-1.
      bit = (bit % 8 == 0) ? bit + 15 : bit - 1;
    }
    bits.push_back(bit);
  }
  return bits;
}
