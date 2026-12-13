#pragma once
#include <cstdint>

namespace air {
struct Settings {
  char wifi_ssid[33];
  char wifi_password[65];
  char script_url[256];
  char token[65];
  char node_name[33];
  uint32_t sample_interval_s;
  uint32_t upload_interval_s;
};

void settings_defaults(Settings& s);
// Always clamps intervals; returns false if ssid/url/token empty or url not https://.
bool settings_validate(Settings& s);
}  // namespace air
