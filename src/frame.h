#pragma once

#include <cstdint>
#include <vector>

// One CAN frame as it arrives from a log or a decoder. Deliberately independent of the DBC and
// I/O layers: the decoder, both log readers and Task 9's JSONL writer all share this type.
struct Frame {
  uint64_t timestamp_us = 0;
  uint32_t id = 0;
  std::vector<uint8_t> data;
};
