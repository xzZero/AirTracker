#include "sched.hpp"

namespace air {

bool upload_due(const SchedState& s, uint32_t now) {
  return s.next_upload_ts == 0 || now >= s.next_upload_ts;
}

void on_upload_result(SchedState& s, uint32_t now, bool ok, uint32_t upload_s) {
  if (ok) {
    s.fail_count = 0;
    s.next_upload_ts = now + upload_s;
    return;
  }
  if (s.fail_count < 255) s.fail_count++;
  const uint32_t cap = upload_s > 3600 ? upload_s : 3600;
  // Shift >= 32 is UB; once past 31 the cap applies anyway.
  uint64_t d = s.fail_count - 1 >= 32 ? cap : (static_cast<uint64_t>(upload_s) << (s.fail_count - 1));
  if (d > cap) d = cap;
  s.next_upload_ts = now + static_cast<uint32_t>(d);
}

uint32_t sleep_ms(uint32_t awake_ms, uint32_t sample_s) {
  const uint64_t total = static_cast<uint64_t>(sample_s) * 1000u;
  if (total < awake_ms + 1000ull) return 1000;
  return static_cast<uint32_t>(total - awake_ms);
}

}  // namespace air
