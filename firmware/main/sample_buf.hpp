#pragma once
#include <cstdint>
#include <cstring>
#include "filter.hpp"

namespace air {

// Fixed point: t 0.01 C, h 0.01 %, p Pa.
struct Sample { uint32_t ts, seq; int16_t t_c; uint16_t h_c; uint32_t p_pa; };
constexpr int16_t T_NONE = INT16_MIN;
constexpr uint16_t H_NONE = UINT16_MAX;
constexpr uint32_t P_NONE = UINT32_MAX;

// POD so it can live in RTC memory.
template <uint16_t CAP>
struct SampleBuf {
  static_assert(CAP >= 2, "CAP too small");
  uint16_t count;
  Sample items[CAP];

  void push(const Sample& s) {
    if (count >= CAP) {
      // Thin the oldest half (keep every 2nd), keep the newest half intact.
      const uint16_t half = CAP / 2;
      uint16_t k = 0;
      for (uint16_t i = 0; i < half; i += 2) items[k++] = items[i];
      for (uint16_t i = half; i < CAP; i++) items[k++] = items[i];
      count = k;
    }
    items[count++] = s;
  }
  const Sample& at(uint16_t i) const { return items[i]; }
  void drop_front(uint16_t n) {
    if (n >= count) { count = 0; return; }
    std::memmove(items, items + n, sizeof(Sample) * (count - n));
    count = static_cast<uint16_t>(count - n);
  }
};

// Reading units: t degC, h %, p hPa. NAN -> *_NONE.
Sample sample_from(Reading r, uint32_t ts, uint32_t seq);

}  // namespace air
