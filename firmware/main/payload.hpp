#pragma once
#include <cstdint>
#include <cstddef>
#include <cstdio>
#include "sample_buf.hpp"

namespace air {

struct PayloadMeta {
  const char *token, *id, *name, *fw, *ota_result;  // ota_result nullptr -> null
  int rssi;
  uint32_t sample_interval, upload_interval, glitches, boot_id;
  bool sensor_ok;
};

namespace detail {
// Append helpers: return false when out of room. pos advances; buf stays NUL-terminated.
bool put_str(char* buf, size_t len, size_t& pos, const char* s);
bool put_json_str(char* buf, size_t len, size_t& pos, const char* s);  // quoted + escaped
bool put_fixed2(char* buf, size_t len, size_t& pos, int32_t v);        // v/100 with 2 decimals, or "null" if !ok
bool put_fmt_u(char* buf, size_t len, size_t& pos, const char* fmt, uint32_t v);
bool put_fmt_i(char* buf, size_t len, size_t& pos, const char* fmt, int v);
}  // namespace detail

// Emits the oldest n samples (index 0..n-1). Returns bytes written or -1 if too small.
template <uint16_t CAP>
int payload_build(char* buf, size_t len, const PayloadMeta& m, const SampleBuf<CAP>& sb,
                  uint16_t n, uint32_t now) {
  using namespace detail;
  size_t pos = 0;
  if (len == 0) return -1;
  buf[0] = 0;
  bool ok = put_str(buf, len, pos, "{\"token\":") && put_json_str(buf, len, pos, m.token) &&
            put_str(buf, len, pos, ",\"id\":") && put_json_str(buf, len, pos, m.id) &&
            put_str(buf, len, pos, ",\"name\":") && put_json_str(buf, len, pos, m.name) &&
            put_str(buf, len, pos, ",\"fw\":") && put_json_str(buf, len, pos, m.fw) &&
            put_fmt_i(buf, len, pos, ",\"rssi\":%d", m.rssi) &&
            put_fmt_u(buf, len, pos, ",\"sample_interval\":%lu", m.sample_interval) &&
            put_fmt_u(buf, len, pos, ",\"upload_interval\":%lu", m.upload_interval) &&
            put_str(buf, len, pos, m.sensor_ok ? ",\"sensor\":true" : ",\"sensor\":false") &&
            put_fmt_u(buf, len, pos, ",\"glitches\":%lu", m.glitches) &&
            put_fmt_u(buf, len, pos, ",\"boot\":%lu", m.boot_id) &&
            put_str(buf, len, pos, ",\"ota\":") &&
            (m.ota_result ? put_json_str(buf, len, pos, m.ota_result) : put_str(buf, len, pos, "null")) &&
            put_str(buf, len, pos, ",\"samples\":[");
  if (n > sb.count) n = sb.count;
  for (uint16_t i = 0; ok && i < n; i++) {
    const Sample& s = sb.at(i);
    const uint32_t age = now > s.ts ? now - s.ts : 0;
    ok = put_str(buf, len, pos, i ? ",{" : "{") &&
         put_fmt_u(buf, len, pos, "\"seq\":%lu", s.seq) &&
         put_fmt_u(buf, len, pos, ",\"age\":%lu", age) &&
         put_str(buf, len, pos, ",\"t\":") &&
         (s.t_c == T_NONE ? put_str(buf, len, pos, "null") : put_fixed2(buf, len, pos, s.t_c)) &&
         put_str(buf, len, pos, ",\"h\":") &&
         (s.h_c == H_NONE ? put_str(buf, len, pos, "null") : put_fixed2(buf, len, pos, s.h_c)) &&
         put_str(buf, len, pos, ",\"p\":") &&
         (s.p_pa == P_NONE ? put_str(buf, len, pos, "null")
                           : put_fixed2(buf, len, pos, static_cast<int32_t>(s.p_pa))) &&
         put_str(buf, len, pos, "}");
  }
  ok = ok && put_str(buf, len, pos, "]}");
  return ok ? static_cast<int>(pos) : -1;
}

}  // namespace air
