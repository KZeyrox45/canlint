#pragma once

#include <cstdint>
#include <ostream>
#include <unordered_map>

#include "dbc/ast.h"
#include "frame.h"

// Turns frames into one JSON line each, using a parsed DBC. Frames unknown to the database are
// counted and produce no output; decoding a frame never throws.
class Decoder {
 public:
  explicit Decoder(const dbc::Database& db);

  void decode(const Frame& frame, std::ostream& out);
  uint64_t unknown_ids() const;

 private:
  std::unordered_map<uint32_t, const dbc::Message*> by_id_;
  uint64_t unknown_ids_ = 0;
};
