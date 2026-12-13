#include "ota_check.hpp"
#include <cstring>

namespace air {
namespace {
int hex_val(char c) {
  if (c >= '0' && c <= '9') return c - '0';
  if (c >= 'a' && c <= 'f') return c - 'a' + 10;
  if (c >= 'A' && c <= 'F') return c - 'A' + 10;
  return -1;
}

bool is_sha_hex(const char* hex) {
  if (!hex || std::strlen(hex) != 64) return false;
  for (int i = 0; i < 64; ++i)
    if (hex_val(hex[i]) < 0) return false;
  return true;
}
}  // namespace

bool ota_url_ok(const char* url, const char* sha256_hex) {
  if (!url) return false;
  bool has_sha = sha256_hex && sha256_hex[0];
  if (has_sha && !is_sha_hex(sha256_hex)) return false;
  if (std::strncmp(url, "https://", 8) == 0) return url[8] != 0;
  if (std::strncmp(url, "http://", 7) == 0) return url[7] != 0 && has_sha;
  return false;
}

bool sha256_hex_equal(const uint8_t digest[32], const char* hex) {
  if (!is_sha_hex(hex)) return false;
  for (int i = 0; i < 32; ++i)
    if (((hex_val(hex[2 * i]) << 4) | hex_val(hex[2 * i + 1])) != digest[i]) return false;
  return true;
}
}  // namespace air
