#include "bench/bench.h"

#ifdef _WIN32
// clang-format off
#include <windows.h>  // psapi.h needs the Windows types declared here
#include <psapi.h>
// clang-format on
#else
#include <sys/resource.h>
#endif

#include <cassert>
#include <chrono>
#include <ostream>
#include <streambuf>
#include <vector>

#include "decode/decoder.h"
#include "frame.h"

namespace {

// Swallows the decoder's JSON so the timed region is decode plus formatting, not terminal IO.
class CountingBuf : public std::streambuf {
 public:
  // shortcut: the count is only visible through this accessor and BenchResult is pinned with no
  // byte-count field; add one (or a debug hook) if the number ever has to be reported.
  uint64_t bytes() const { return bytes_; }

 protected:
  int_type overflow(int_type ch) override {
    if (traits_type::eq_int_type(ch, traits_type::eof())) return traits_type::not_eof(ch);
    ++bytes_;
    return ch;
  }

  std::streamsize xsputn(const char*, std::streamsize count) override {
    bytes_ += static_cast<uint64_t>(count);
    return count;
  }

 private:
  uint64_t bytes_ = 0;
};

uint64_t peak_rss_kb() {
#ifdef _WIN32
  PROCESS_MEMORY_COUNTERS counters{};
  if (GetProcessMemoryInfo(GetCurrentProcess(), &counters, sizeof counters) == 0) return 0;
  return static_cast<uint64_t>(counters.PeakWorkingSetSize / 1024);
#elif defined(__APPLE__)
  rusage usage{};
  if (getrusage(RUSAGE_SELF, &usage) != 0) return 0;
  return static_cast<uint64_t>(usage.ru_maxrss) / 1024;  // bytes on macOS
#else
  rusage usage{};
  if (getrusage(RUSAGE_SELF, &usage) != 0) return 0;
  return static_cast<uint64_t>(usage.ru_maxrss);  // kilobytes on Linux
#endif
}

// xorshift64*: the payload stream is deterministic so a run can be repeated byte for byte.
uint64_t xorshift64_star(uint64_t& state) {
  state ^= state >> 12;
  state ^= state << 25;
  state ^= state >> 27;
  return state * 0x2545F4914F6CDD1DULL;
}

}  // namespace

BenchResult run_bench(const dbc::Database& db, uint64_t frames) {
  BenchResult result;
  if (frames == 0) return result;

  std::vector<const dbc::Message*> messages;
  for (const dbc::Message& message : db.messages) {
    if (message.length != 0 && message.length <= 64) messages.push_back(&message);
  }
  // Nothing can be cycled, so there is no frame to measure; report zeros rather than divide by 0.
  if (messages.empty()) return result;

  CountingBuf sink_buf;
  std::ostream sink(&sink_buf);
  Decoder decoder(db);
  Frame frame;
  uint64_t rng = 42;

  const auto start = std::chrono::steady_clock::now();
  for (uint64_t i = 0; i < frames; ++i) {
    const dbc::Message& message = *messages[static_cast<size_t>(i) % messages.size()];
    frame.timestamp_us = 1700000000000000ULL + i * 10000ULL;
    frame.id = message.id;
    frame.data.resize(message.length);
    for (uint8_t& byte : frame.data) byte = static_cast<uint8_t>(xorshift64_star(rng) >> 56);
    decoder.decode(frame, sink);
  }
  const double elapsed =
      std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count();
  // A sink that swallowed every write would make the rate above meaningless, not fast. This guard
  // is inert in a release build: NDEBUG compiles the assert out.
  assert(sink_buf.bytes() > 0);

  result.frames = frames;
  result.peak_rss_kb = peak_rss_kb();
  if (elapsed > 0.0) result.frames_per_second = static_cast<double>(frames) / elapsed;
  return result;
}
