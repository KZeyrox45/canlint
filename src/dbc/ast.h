#pragma once

#include <cstdint>
#include <map>
#include <string>
#include <utility>
#include <vector>

namespace dbc {

// One signal as written in the DBC file. Units, factors and bit layout are kept exactly as
// parsed; scaling and bit extraction belong to the codec, not to the AST.
struct Signal {
  std::string name;
  uint32_t start_bit = 0;
  uint32_t size = 0;
  bool little_endian = true;
  bool is_signed = false;
  double factor = 1.0;
  double offset = 0.0;
  double minimum = 0.0;
  double maximum = 0.0;
  std::string unit;
  std::vector<std::string> receivers;
  bool is_multiplexor = false;
  int mux_value = -1;
  int valtype = 0;
  int line = 0;  // 1-based line of the SG_ statement, for diagnostics
};

struct Message {
  uint32_t id = 0;
  std::string name;
  uint32_t length = 0;
  std::string sender;
  std::vector<Signal> signals;
  int line = 0;  // 1-based line of the BO_ statement, for diagnostics
};

// One VAL_ statement as written. The table itself is not needed before the codec, but the
// validator must report references to messages or signals that do not exist, with the line of
// the VAL_ statement, so the reference is kept verbatim.
struct ValueTableRef {
  uint32_t message_id = 0;
  std::string signal;
  int line = 0;
};

struct Database {
  std::string version;
  std::vector<Message> messages;
  std::vector<ValueTableRef> value_table_refs;
  // VAL_ tables are parsed in a later task; the field exists now so the AST stays stable.
  std::map<std::string, std::vector<std::pair<int64_t, std::string>>> value_tables;
};

// A DBC without a single BO_ cannot describe a bus. Every command treats that as a parse failure
// instead of silently doing nothing.
inline bool has_messages(const Database& db) { return !db.messages.empty(); }

}  // namespace dbc
