#pragma once
#include <cstddef>
#include "esp_err.h"
#include "settings_validate.hpp"

namespace air {
// Wi-Fi STA on, join s.wifi_ssid (RTC BSSID/channel cache, falls back to full scan).
// Call net_stop() afterwards whatever the result.
esp_err_t net_connect(const Settings& s, uint32_t timeout_ms, int& rssi);
// POST JSON; on 301/302/303/307 GET the Location (max 1 hop). reply is NUL-terminated,
// truncated to reply_len-1. status = final HTTP status.
esp_err_t net_post(const char* url, const char* body, char* reply, size_t reply_len, int& status);
void net_stop();

// For the portal (Wi-Fi already started in APSTA): create the STA netif once, then join.
void net_sta_netif();
esp_err_t net_sta_join(const Settings& s, uint32_t timeout_ms, int& rssi);
}  // namespace air
