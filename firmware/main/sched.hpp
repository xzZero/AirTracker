#pragma once
#include <cstdint>

namespace air {

struct SchedState { uint32_t next_upload_ts; uint8_t fail_count; };

bool upload_due(const SchedState& s, uint32_t now);  // next_upload_ts == 0 -> due
void on_upload_result(SchedState& s, uint32_t now, bool ok, uint32_t upload_s);
uint32_t sleep_ms(uint32_t awake_ms, uint32_t sample_s);  // sample - awake, min 1000

}  // namespace air
