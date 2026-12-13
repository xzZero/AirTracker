#include "settings_validate.hpp"
#include <cstring>

namespace air {

void settings_defaults(Settings& s) {
  std::memset(&s, 0, sizeof(s));
  s.sample_interval_s = 60;
  s.upload_interval_s = 300;
}

bool settings_validate(Settings& s) {
  if (s.sample_interval_s < 10) s.sample_interval_s = 10;
  if (s.sample_interval_s > 3600) s.sample_interval_s = 3600;
  if (s.upload_interval_s < s.sample_interval_s) s.upload_interval_s = s.sample_interval_s;
  if (s.upload_interval_s > 3600) s.upload_interval_s = 3600;
  return s.wifi_ssid[0] != 0 && s.token[0] != 0 && s.script_url[0] != 0 &&
         std::strncmp(s.script_url, "https://", 8) == 0;
}

}  // namespace air
