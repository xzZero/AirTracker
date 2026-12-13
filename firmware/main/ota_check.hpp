#pragma once
#include <cstdint>

namespace air {
// https:// -> sha256_hex optional (nullptr/"" or 64 hex); http:// -> 64 hex required.
bool ota_url_ok(const char* url, const char* sha256_hex);
// True if hex is exactly 64 hex digits (any case) equal to digest.
bool sha256_hex_equal(const uint8_t digest[32], const char* hex);
}  // namespace air
