#include "filter.hpp"

#include <cmath>

namespace air {

namespace {

float& ch(Reading& r, int i) { return i == 0 ? r.t : (i == 1 ? r.h : r.p); }
float ch(const Reading& r, int i) { return i == 0 ? r.t : (i == 1 ? r.h : r.p); }

const float kLo[3] = {-40.0f, 0.0f, 300.0f};
const float kHi[3] = {85.0f, 100.0f, 1100.0f};
const float kJump[3] = {5.0f, 20.0f, 5.0f};  // per minute

float median_of(float* v, int n) {
  if (n == 0) return NAN;
  for (int i = 1; i < n; i++) {
    float x = v[i];
    int j = i - 1;
    while (j >= 0 && v[j] > x) { v[j + 1] = v[j]; j--; }
    v[j + 1] = x;
  }
  return (n & 1) ? v[n / 2] : (v[n / 2 - 1] + v[n / 2]) * 0.5f;
}

}  // namespace

Reading median5(const Reading r[5]) {
  Reading out;
  for (int c = 0; c < 3; c++) {
    float v[5];
    int n = 0;
    for (int i = 0; i < 5; i++) {
      float x = ch(r[i], c);
      if (!std::isnan(x)) v[n++] = x;
    }
    ch(out, c) = median_of(v, n);
  }
  return out;
}

bool filter_apply(FilterState& s, Reading in, uint32_t dt_s, Reading& out) {
  float scale = dt_s > 60 ? (float)dt_s / 60.0f : 1.0f;
  bool any = false;
  for (int c = 0; c < 3; c++) {
    float v = ch(in, c);
    float& o = ch(out, c);
    float& last = ch(s.last, c);
    float& sus = ch(s.suspect, c);
    uint8_t bit = (uint8_t)(1u << c);
    o = NAN;
    if (std::isnan(v) || v < kLo[c] || v > kHi[c]) {
      s.glitches++;
      if (!s.has_last) last = NAN;  // zero-init state: no baseline yet
      continue;
    }
    float lim = kJump[c] * scale;
    bool accept = true;
    if (!s.has_last || std::isnan(last)) {
      // range check only
    } else if (s.suspect_mask & bit) {
      if (std::fabs(v - sus) <= lim) {
        // jump confirmed
      } else if (std::fabs(v - last) <= lim) {
        s.glitches++;  // the suspect was a glitch
      } else {
        sus = v;
        s.glitches++;  // previous suspect was a glitch; new one pending
        accept = false;
      }
    } else if (std::fabs(v - last) > lim) {
      sus = v;
      s.suspect_mask |= bit;
      accept = false;
    }
    if (accept) {
      o = v;
      last = v;
      s.suspect_mask &= (uint8_t)~bit;
      any = true;
    }
  }
  s.has_last = true;
  return any;
}

void filter_note_raw(FilterState& s, int32_t adc_t, int32_t adc_p, int32_t adc_h) {
  if (adc_t == s.raw_prev[0] && adc_p == s.raw_prev[1] && adc_h == s.raw_prev[2]) {
    if (s.same_count < 255) s.same_count++;
  } else {
    s.same_count = 0;
    s.raw_prev[0] = adc_t;
    s.raw_prev[1] = adc_p;
    s.raw_prev[2] = adc_h;
  }
}

bool filter_stuck(const FilterState& s) { return s.same_count >= 10; }

}  // namespace air
