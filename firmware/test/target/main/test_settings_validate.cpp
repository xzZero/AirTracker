#include "unity.h"
#include "settings_validate.hpp"
#include <cstring>

using namespace air;

static Settings good() {
  Settings s;
  settings_defaults(s);
  std::strcpy(s.wifi_ssid, "net");
  std::strcpy(s.script_url, "https://script.google.com/macros/s/X/exec");
  std::strcpy(s.token, "tok");
  return s;
}

TEST_CASE("validate rejects empty ssid", "[pure]") {
  Settings s = good();
  TEST_ASSERT_TRUE(settings_validate(s));
  s.wifi_ssid[0] = 0;
  TEST_ASSERT_FALSE(settings_validate(s));
}

TEST_CASE("clamps 5->10, 9999->3600", "[pure]") {
  Settings s = good();
  s.sample_interval_s = 5;
  s.upload_interval_s = 9999;
  TEST_ASSERT_TRUE(settings_validate(s));
  TEST_ASSERT_EQUAL_UINT32(10, s.sample_interval_s);
  TEST_ASSERT_EQUAL_UINT32(3600, s.upload_interval_s);
}

TEST_CASE("upload below sample raised", "[pure]") {
  Settings s = good();
  s.sample_interval_s = 120;
  s.upload_interval_s = 30;
  TEST_ASSERT_TRUE(settings_validate(s));
  TEST_ASSERT_EQUAL_UINT32(120, s.upload_interval_s);
}

TEST_CASE("rejects http url", "[pure]") {
  Settings s = good();
  std::strcpy(s.script_url, "http://example.com/exec");
  TEST_ASSERT_FALSE(settings_validate(s));
}
