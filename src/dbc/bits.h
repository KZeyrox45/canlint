#pragma once

#include <cstdint>
#include <vector>

#include "dbc/ast.h"

// The physical bits a signal occupies, in the order the codec reads them. Bit 8*k+i means byte k,
// bit i.
//
// Intel: LSB first, ascending. Motorola: MSB first, descending within a byte, and bit 0 of a byte
// is followed by bit 7 of the next byte. The two orders differ, so the list is signal read order:
// never round-trip through a sorted list, or the Motorola order is lost.
//
// This is the single definition of bit occupancy: the validator and the codec both call it.
// Callers bound the signal first; validate() rejects size 0 and size > 64 before calling, so the
// loop never allocates more than 64 entries. The walk is 64-bit: a hostile start_bit may exceed
// INT_MAX, and narrowing it first would make the arithmetic overflow.
std::vector<int64_t> occupied_bits(const dbc::Signal& s);
