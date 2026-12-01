#pragma once

#include <vector>

#include "dbc/ast.h"

// The physical bits a signal occupies, in the order the codec reads them, most significant bit
// first: Intel signals run upwards from the start bit (so the list is ascending), Motorola
// signals run downwards and wrap from bit 0 of a byte to bit 7 of the previous one (so the list
// is the signal's own bit order, not sorted). Bit 8*k+i means byte k, bit i.
//
// The returned order is deliberately signal read order, not sorted ascending: Task 5 consumes it
// as-is, and sorting a Motorola list would destroy the MSB-first order it needs.
//
// This is the single definition of bit occupancy: the validator and the codec both call it.
// Callers bound the signal first; validate() rejects size 0 and size > 64 before calling, so the
// loop never allocates more than 64 entries.
std::vector<int> occupied_bits(const dbc::Signal& s);
