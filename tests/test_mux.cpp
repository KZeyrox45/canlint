#include <gtest/gtest.h>

#include <cstdint>
#include <string>
#include <utility>
#include <vector>

#include "dbc/ast.h"
#include "dbc/mux.h"

namespace {

dbc::Signal make_signal(std::string name, uint32_t start, uint32_t size, int mux_value = -1) {
  dbc::Signal s;
  s.name = std::move(name);
  s.start_bit = start;
  s.size = size;
  s.little_endian = true;
  s.mux_value = mux_value;
  return s;
}

dbc::Signal make_multiplexor(std::string name, uint32_t start, uint32_t size) {
  dbc::Signal s = make_signal(std::move(name), start, size);
  s.is_multiplexor = true;
  return s;
}

dbc::Message make_message(std::vector<dbc::Signal> signals) {
  dbc::Message m;
  m.length = 8;
  m.signals = std::move(signals);
  return m;
}

// Names in order, so a swapped branch selection cannot pass unnoticed.
std::vector<std::string> names(const std::vector<const dbc::Signal*>& signals) {
  std::vector<std::string> out;
  out.reserve(signals.size());
  for (const dbc::Signal* s : signals) out.push_back(s->name);
  return out;
}

}  // namespace

TEST(Mux, NoMultiplexorActivatesEverything) {
  const dbc::Message msg = make_message({make_signal("A", 0, 8), make_signal("B", 8, 8)});
  const std::vector<uint8_t> payload{0x00};
  EXPECT_EQ(names(dbc::active_signals(msg, payload)), (std::vector<std::string>{"A", "B"}));
}

TEST(Mux, SelectorPicksOneBranch) {
  const dbc::Message msg = make_message(
      {make_multiplexor("M", 0, 8), make_signal("A", 8, 8, 1), make_signal("B", 16, 8, 2)});
  const std::vector<std::string> expected{"M", "B"};
  const std::vector<uint8_t> one{0x01};
  const std::vector<uint8_t> two{0x02};

  const std::vector<const dbc::Signal*> low = dbc::active_signals(msg, one);
  ASSERT_EQ(low.size(), expected.size());
  EXPECT_EQ(names(low), (std::vector<std::string>{"M", "A"}));

  const std::vector<const dbc::Signal*> high = dbc::active_signals(msg, two);
  ASSERT_EQ(high.size(), expected.size());
  EXPECT_EQ(names(high), expected);
}

TEST(Mux, MultiplexorItselfIsAlwaysActive) {
  const dbc::Message msg = make_message(
      {make_multiplexor("M", 0, 8), make_signal("A", 8, 8, 1), make_signal("B", 16, 8, 2)});
  const std::vector<uint8_t> unknown{0x03};
  EXPECT_EQ(names(dbc::active_signals(msg, unknown)), (std::vector<std::string>{"M"}));
}

TEST(Mux, UnknownSelectorActivatesOnlyUntagged) {
  const dbc::Message msg = make_message({make_signal("P", 0, 8), make_multiplexor("M", 8, 8),
                                         make_signal("A", 16, 8, 1), make_signal("B", 24, 8, 2)});
  const std::vector<uint8_t> unknown{0x00, 0x03};
  EXPECT_EQ(names(dbc::active_signals(msg, unknown)), (std::vector<std::string>{"P", "M"}));
}

TEST(Mux, MultiplexorRawWideEnoughToExceedInt) {
  const dbc::Message msg = make_message(
      {make_multiplexor("M", 0, 16), make_signal("A", 16, 8, 40000), make_signal("B", 24, 8, 1)});
  const std::vector<uint8_t> payload{0x40, 0x9C};  // 40000 little-endian
  EXPECT_EQ(names(dbc::active_signals(msg, payload)), (std::vector<std::string>{"M", "A"}));
}

TEST(Mux, FittingSelectorButNoBranchStillKeepsUntagged) {
  const dbc::Message msg = make_message(
      {make_signal("P", 0, 8), make_multiplexor("M", 8, 8), make_signal("A", 16, 8, 1)});
  const std::vector<uint8_t> payload{0x00, 0x07};
  EXPECT_EQ(names(dbc::active_signals(msg, payload)), (std::vector<std::string>{"P", "M"}));
}

// The selector itself does not fit in the payload: it cannot select anything, so only the
// multiplexor and the untagged signals stay active.
TEST(Mux, SelectorOutsidePayloadKeepsOnlyUntagged) {
  const dbc::Message msg = make_message(
      {make_signal("P", 0, 8), make_multiplexor("M", 56, 16), make_signal("A", 16, 8, 1)});
  const std::vector<uint8_t> payload{0x00, 0x01};
  EXPECT_EQ(names(dbc::active_signals(msg, payload)), (std::vector<std::string>{"P", "M"}));
}
