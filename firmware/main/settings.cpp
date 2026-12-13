#include "settings.hpp"
#include <cstring>
#include "cJSON.h"
#include "nvs.h"

namespace air {

extern "C" const char _binary_config_json_start[];
extern "C" const char _binary_config_json_end[];

namespace {
constexpr const char* kNs = "air";
constexpr const char* kBlob = "settings";
constexpr const char* kHashKey = "cfg_hash";

uint32_t fnv1a(const uint8_t* p, size_t n) {
  uint32_t h = 2166136261u;
  for (size_t i = 0; i < n; i++) {
    h ^= p[i];
    h *= 16777619u;
  }
  return h;
}

void set_str(cJSON* root, const char* key, char* dst, size_t cap) {
  const cJSON* it = cJSON_GetObjectItemCaseSensitive(root, key);
  if (cJSON_IsString(it) && it->valuestring && it->valuestring[0]) {
    std::strncpy(dst, it->valuestring, cap - 1);
    dst[cap - 1] = 0;
  }
}

void set_num(cJSON* root, const char* key, uint32_t& dst) {
  const cJSON* it = cJSON_GetObjectItemCaseSensitive(root, key);
  if (cJSON_IsNumber(it) && it->valuedouble > 0) dst = (uint32_t)it->valuedouble;
}
}  // namespace

esp_err_t settings_load(Settings& s) {
  settings_defaults(s);
  nvs_handle_t h;
  esp_err_t e = nvs_open(kNs, NVS_READONLY, &h);
  if (e == ESP_ERR_NVS_NOT_FOUND) return ESP_OK;
  if (e != ESP_OK) return e;
  // Copy the common prefix so a blob written by an older/newer image still loads after OTA.
  // shortcut: only append-only changes to Settings stay compatible; add a version field if a
  // field is ever resized or reordered.
  static uint8_t raw[1024];
  size_t len = 0;
  e = nvs_get_blob(h, kBlob, nullptr, &len);
  if (e == ESP_OK && (len == 0 || len > sizeof(raw))) e = ESP_ERR_NVS_INVALID_LENGTH;
  if (e == ESP_OK) e = nvs_get_blob(h, kBlob, raw, &len);
  nvs_close(h);
  if (e == ESP_OK) {
    std::memcpy(&s, raw, len < sizeof(s) ? len : sizeof(s));  // missing tail keeps defaults
    // Guard against unterminated strings from a corrupt blob.
    s.wifi_ssid[sizeof(s.wifi_ssid) - 1] = 0;
    s.wifi_password[sizeof(s.wifi_password) - 1] = 0;
    s.script_url[sizeof(s.script_url) - 1] = 0;
    s.token[sizeof(s.token) - 1] = 0;
    s.node_name[sizeof(s.node_name) - 1] = 0;
    return ESP_OK;
  }
  return (e == ESP_ERR_NVS_NOT_FOUND || e == ESP_ERR_NVS_INVALID_LENGTH) ? ESP_OK : e;
}

esp_err_t settings_save(const Settings& s) {
  nvs_handle_t h;
  esp_err_t e = nvs_open(kNs, NVS_READWRITE, &h);
  if (e != ESP_OK) return e;
  e = nvs_set_blob(h, kBlob, &s, sizeof(s));
  if (e == ESP_OK) e = nvs_commit(h);
  nvs_close(h);
  return e;
}

esp_err_t settings_erase() {
  nvs_handle_t h;
  esp_err_t e = nvs_open(kNs, NVS_READWRITE, &h);
  if (e != ESP_OK) return e;
  e = nvs_erase_all(h);
  if (e == ESP_OK) e = nvs_commit(h);
  nvs_close(h);
  return e;
}

bool settings_apply_embedded(Settings& s) {
  const size_t n = (size_t)(_binary_config_json_end - _binary_config_json_start) - 1;  // minus NUL
  if (n == 0) return false;
  const uint32_t hash = fnv1a((const uint8_t*)_binary_config_json_start, n);

  nvs_handle_t h;
  uint32_t stored = 0;
  if (nvs_open(kNs, NVS_READONLY, &h) == ESP_OK) {
    nvs_get_u32(h, kHashKey, &stored);
    nvs_close(h);
    if (stored == hash) return false;  // already applied
  }

  cJSON* root = cJSON_ParseWithLength(_binary_config_json_start, n);
  if (!root) return false;
  set_str(root, "wifi_ssid", s.wifi_ssid, sizeof(s.wifi_ssid));
  set_str(root, "wifi_password", s.wifi_password, sizeof(s.wifi_password));
  set_str(root, "script_url", s.script_url, sizeof(s.script_url));
  set_str(root, "token", s.token, sizeof(s.token));
  set_str(root, "node_name", s.node_name, sizeof(s.node_name));
  set_num(root, "sample_interval_s", s.sample_interval_s);
  set_num(root, "upload_interval_s", s.upload_interval_s);
  cJSON_Delete(root);

  settings_validate(s);  // clamp only; incomplete config is handled by caller
  if (settings_save(s) != ESP_OK) return false;
  if (nvs_open(kNs, NVS_READWRITE, &h) == ESP_OK) {
    nvs_set_u32(h, kHashKey, hash);
    nvs_commit(h);
    nvs_close(h);
  }
  return true;
}

}  // namespace air
