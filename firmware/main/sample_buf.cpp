#include "sample_buf.hpp"
#include <cmath>

namespace air {

Sample sample_from(Reading r, uint32_t ts, uint32_t seq) {
  Sample s;
  s.ts = ts;
  s.seq = seq;
  s.t_c = std::isnan(r.t) ? T_NONE : static_cast<int16_t>(std::lround(r.t * 100.0f));
  s.h_c = std::isnan(r.h) ? H_NONE : static_cast<uint16_t>(std::lround(r.h * 100.0f));
  s.p_pa = std::isnan(r.p) ? P_NONE : static_cast<uint32_t>(std::lround(r.p * 100.0f));
  return s;
}

}  // namespace air
