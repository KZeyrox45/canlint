#pragma once

#include <cstdint>
#include <istream>
#include <memory>

#include "frame.h"

// Pulls frames out of a text log one line at a time. next() returns false at EOF and leaves the
// frame untouched; malformed lines are counted in skipped_lines() and never abort the stream.
class LogReader {
 public:
  virtual ~LogReader() = default;
  virtual bool next(Frame&) = 0;
  virtual uint64_t skipped_lines() const = 0;
};

// candump -L output: "(1700000000.123456) can0 1A2#DEADBEEF".
std::unique_ptr<LogReader> open_candump(std::istream& in);

// CSV with the header "timestamp_us,id,data_hex" and rows "1700000000123456,1a2,DEADBEEF".
std::unique_ptr<LogReader> open_csv(std::istream& in);
