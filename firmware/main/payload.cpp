#include "payload.hpp"

namespace air {
namespace detail {

bool put_str(char* buf, size_t len, size_t& pos, const char* s) {
  const size_t n = std::strlen(s);
  if (pos + n + 1 > len) return false;
  std::memcpy(buf + pos, s, n + 1);
  pos += n;
  return true;
}

bool put_json_str(char* buf, size_t len, size_t& pos, const char* s) {
  if (!s) s = "";
  if (pos + 2 > len) return false;
  buf[pos++] = '"';
  for (; *s; s++) {
    const unsigned char c = static_cast<unsigned char>(*s);
    char tmp[8];
    if (c == '"') std::strcpy(tmp, "\\\"");
    else if (c == '\\') std::strcpy(tmp, "\\\\");
    else if (c < 0x20) std::snprintf(tmp, sizeof tmp, "\\u%04x", c);
    else { tmp[0] = static_cast<char>(c); tmp[1] = 0; }
    if (!put_str(buf, len, pos, tmp)) return false;
  }
  return put_str(buf, len, pos, "\"");
}

// Formats from integers to dodge float rounding; handles -5 -> "-0.05".
bool put_fixed2(char* buf, size_t len, size_t& pos, int32_t v) {
  const bool neg = v < 0;
  const uint32_t a = neg ? 0u - static_cast<uint32_t>(v) : static_cast<uint32_t>(v);
  return put_fmt_u(buf, len, pos, neg ? "-%lu" : "%lu", a / 100) &&
         put_fmt_u(buf, len, pos, ".%02lu", a % 100);
}

bool put_fmt_u(char* buf, size_t len, size_t& pos, const char* fmt, uint32_t v) {
  char tmp[32];
  std::snprintf(tmp, sizeof tmp, fmt, static_cast<unsigned long>(v));
  return put_str(buf, len, pos, tmp);
}

bool put_fmt_i(char* buf, size_t len, size_t& pos, const char* fmt, int v) {
  char tmp[32];
  std::snprintf(tmp, sizeof tmp, fmt, v);
  return put_str(buf, len, pos, tmp);
}

}  // namespace detail
}  // namespace air
