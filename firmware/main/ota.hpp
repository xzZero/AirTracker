#pragma once
#include <cstddef>
#include "esp_err.h"
#include "ota_check.hpp"

namespace air {
// Download url into the inactive slot, verify SHA-256 (if given), set boot partition.
// ESP_ERR_INVALID_ARG: url/sha rejected by ota_url_ok. ESP_ERR_INVALID_CRC: SHA-256 mismatch.
esp_err_t ota_from_url(const char* url, const char* sha256_hex);
// Streamed image (portal file upload): begin, write..., finish (validates + sets boot partition).
esp_err_t ota_begin_stream();
esp_err_t ota_write(const void* data, size_t len);
esp_err_t ota_finish();
void ota_abort();  // drop an unfinished stream; safe to call any time
bool ota_is_pending_verify();
void ota_mark_valid();
// "ok" / "failed:rollback" once after an OTA restart (clears the NVS flag), else nullptr.
const char* ota_take_result();
void ota_set_pending();  // call after the boot partition is set, before esp_restart
}  // namespace air
