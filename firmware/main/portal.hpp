#pragma once
#include <cstdint>
#include "settings_validate.hpp"

namespace air {
// Set by POST /upload-now (RTC memory, survives the deep-sleep hop the portal uses);
// main reads and clears it.
extern bool g_upload_now;

// Captive portal (APSTA, DNS hijack, HTTP). Blocks; returns after timeout_s (extended by
// 60 s while an OTA runs) with httpd, DNS and Wi-Fi stopped. Most actions restart instead.
void portal_run(Settings& s, uint32_t timeout_s);
}  // namespace air
