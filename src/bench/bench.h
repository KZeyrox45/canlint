#pragma once

#include <cstdint>

#include "dbc/ast.h"

struct BenchResult {
  double frames_per_second = 0.0;
  uint64_t peak_rss_kb = 0;
  uint64_t frames = 0;
};

// Decodes `frames` synthetic frames built from `db` into a counting sink and reports the rate and
// the process's peak resident memory. Frames are generated in memory; nothing is read from disk.
BenchResult run_bench(const dbc::Database& db, uint64_t frames);
