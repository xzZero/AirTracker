#pragma once
#include <cstdint>

namespace air {

struct Reading { float t, h, p; };  // degC, %RH, hPa; NAN = missing

// POD, safe to keep in RTC memory (zero-initialise before first use).
struct FilterState {
  Reading last; bool has_last;
  Reading suspect; uint8_t suspect_mask;  // bit0 t, bit1 h, bit2 p
  int32_t raw_prev[3]; uint8_t same_count;
  uint32_t glitches;
};

Reading median5(const Reading r[5]);  // per channel, skips NAN
// Range + jump check per channel; true if any channel of out is valid.
bool filter_apply(FilterState&, Reading in, uint32_t dt_s, Reading& out);
// same_count counts consecutive repeats of the raw triple (resets on any change).
void filter_note_raw(FilterState&, int32_t adc_t, int32_t adc_p, int32_t adc_h);
bool filter_stuck(const FilterState&);  // same_count >= 10, i.e. 11 identical readings

}  // namespace air
