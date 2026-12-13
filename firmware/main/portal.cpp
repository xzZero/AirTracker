#include "portal.hpp"

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <cstring>

#include "cJSON.h"
#include "esp_app_desc.h"
#include "esp_attr.h"
#include "esp_http_server.h"
#include "esp_log.h"
#include "esp_mac.h"
#include "esp_netif.h"
#include "esp_sleep.h"
#include "esp_system.h"
#include "esp_timer.h"
#include "esp_wifi.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

#include "dns_server.h"
#include "net.hpp"
#include "ota.hpp"
#include "settings.hpp"

extern const char portal_html_start[] asm("_binary_portal_html_start");
extern const char portal_html_end[] asm("_binary_portal_html_end");

namespace air {
RTC_DATA_ATTR bool g_upload_now;

namespace {
const char* TAG = "portal";
Settings* s_settings;
volatile bool s_ota_busy;

int hex_val(char c) {
  if (c >= '0' && c <= '9') return c - '0';
  c |= 0x20;
  return c >= 'a' && c <= 'f' ? c - 'a' + 10 : -1;
}

// In place: '+' -> ' ', %XX -> byte.
void url_decode(char* s) {
  char* o = s;
  for (; *s; ++s) {
    if (*s == '+') {
      *o++ = ' ';
    } else if (*s == '%' && hex_val(s[1]) >= 0 && hex_val(s[2]) >= 0) {
      *o++ = char(hex_val(s[1]) * 16 + hex_val(s[2]));
      s += 2;
    } else {
      *o++ = *s;
    }
  }
  *o = 0;
}

// Whole body, NUL-terminated. False if the body does not fit or on socket error.
bool read_body(httpd_req_t* req, char* buf, size_t cap) {
  if (req->content_len >= cap) return false;
  size_t got = 0;
  int timeouts = 0;
  while (got < req->content_len) {
    int r = httpd_req_recv(req, buf + got, req->content_len - got);
    if (r == HTTPD_SOCK_ERR_TIMEOUT && ++timeouts < 3) continue;
    if (r <= 0) return false;
    got += r;
  }
  buf[got] = 0;
  return true;
}

// Calls fn(key, value) for each decoded pair of an urlencoded body (modified in place).
template <typename F>
void for_each_field(char* body, F fn) {
  char* save = nullptr;
  for (char* kv = strtok_r(body, "&", &save); kv; kv = strtok_r(nullptr, "&", &save)) {
    char* v = strchr(kv, '=');
    if (!v) continue;
    *v++ = 0;
    url_decode(kv);
    url_decode(v);
    fn(kv, v);
  }
}

bool put(char* dst, size_t cap, const char* v) {
  if (strlen(v) >= cap) return false;
  strcpy(dst, v);
  return true;
}

// Form -> settings copy -> validate -> NVS. Empty password keeps the saved one unless the SSID changed.
const char* save_form(char* body) {
  Settings n = *s_settings;
  bool ok = true, pw_given = false;
  for_each_field(body, [&](const char* k, const char* v) {
    if (!strcmp(k, "ssid")) ok &= put(n.wifi_ssid, sizeof(n.wifi_ssid), v);
    else if (!strcmp(k, "password") && v[0]) {
      pw_given = true;
      ok &= put(n.wifi_password, sizeof(n.wifi_password), v);
    } else if (!strcmp(k, "name")) ok &= put(n.node_name, sizeof(n.node_name), v);
    else if (!strcmp(k, "url")) ok &= put(n.script_url, sizeof(n.script_url), v);
    else if (!strcmp(k, "token")) ok &= put(n.token, sizeof(n.token), v);
    else if (!strcmp(k, "sample")) n.sample_interval_s = strtoul(v, nullptr, 10);
    else if (!strcmp(k, "upload")) n.upload_interval_s = strtoul(v, nullptr, 10);
  });
  if (!ok) return "A field is too long";
  if (!pw_given && strcmp(n.wifi_ssid, s_settings->wifi_ssid) != 0) n.wifi_password[0] = 0;
  if (!settings_validate(n)) return "Wi-Fi network, Apps Script URL (https://) and token are required";
  if (settings_save(n) != ESP_OK) return "Saving failed";
  *s_settings = n;
  return nullptr;
}

esp_err_t send_json(httpd_req_t* req, cJSON* j) {
  char* txt = cJSON_PrintUnformatted(j);
  cJSON_Delete(j);
  if (!txt) return httpd_resp_send_err(req, HTTPD_500_INTERNAL_SERVER_ERROR, "Out of memory");
  httpd_resp_set_type(req, "application/json");
  esp_err_t err = httpd_resp_sendstr(req, txt);
  cJSON_free(txt);
  return err;
}

// A pending-verify image that serves the portal works; keep it rather than let the reset
// or deep-sleep hop roll it back. Not for the OTA handlers: the boot slot has moved there.
void keep_image() {
  if (ota_is_pending_verify()) ota_mark_valid();
}

void restart_soon() {
  vTaskDelay(pdMS_TO_TICKS(1000));
  esp_restart();
}

esp_err_t h_root(httpd_req_t* req) {
  // No Wi-Fi credentials: serving the page is the only proof the new image works.
  if (!s_settings->wifi_ssid[0] && ota_is_pending_verify()) ota_mark_valid();
  httpd_resp_set_type(req, "text/html");
  // EMBED_TXTFILES appends a NUL before the _end symbol; do not send it.
  return httpd_resp_send(req, portal_html_start, portal_html_end - portal_html_start - 1);
}

esp_err_t h_settings(httpd_req_t* req) {
  cJSON* j = cJSON_CreateObject();
  cJSON_AddStringToObject(j, "ssid", s_settings->wifi_ssid);
  cJSON_AddBoolToObject(j, "has_password", s_settings->wifi_password[0] != 0);
  cJSON_AddStringToObject(j, "name", s_settings->node_name);
  cJSON_AddStringToObject(j, "url", s_settings->script_url);
  cJSON_AddStringToObject(j, "token", s_settings->token);
  cJSON_AddNumberToObject(j, "sample", s_settings->sample_interval_s);
  cJSON_AddNumberToObject(j, "upload", s_settings->upload_interval_s);
  cJSON_AddStringToObject(j, "fw", esp_app_get_description()->version);
  return send_json(req, j);
}

esp_err_t h_scan(httpd_req_t* req) {
  constexpr uint16_t kMax = 20;
  static wifi_ap_record_t recs[kMax];
  uint16_t n = kMax;
  cJSON* arr = cJSON_CreateArray();
  if (esp_wifi_scan_start(nullptr, true) == ESP_OK && esp_wifi_scan_get_ap_records(&n, recs) == ESP_OK) {
    for (uint16_t i = 0; i < n; ++i) {
      if (!recs[i].ssid[0]) continue;
      cJSON* o = cJSON_CreateObject();
      cJSON_AddStringToObject(o, "ssid", reinterpret_cast<const char*>(recs[i].ssid));
      cJSON_AddNumberToObject(o, "rssi", recs[i].rssi);
      cJSON_AddItemToArray(arr, o);
    }
  }
  return send_json(req, arr);
}

esp_err_t h_save(httpd_req_t* req) {
  char body[1024];
  if (!read_body(req, body, sizeof(body))) return httpd_resp_send_err(req, HTTPD_400_BAD_REQUEST, "Bad request");
  if (const char* e = save_form(body)) return httpd_resp_send_err(req, HTTPD_400_BAD_REQUEST, e);
  httpd_resp_sendstr(req, "Saved, restarting");
  keep_image();
  restart_soon();
  return ESP_OK;
}

esp_err_t h_restart(httpd_req_t* req) {
  httpd_resp_sendstr(req, "Restarting");
  keep_image();
  restart_soon();
  return ESP_OK;
}

esp_err_t h_upload_now(httpd_req_t* req) {
  char body[1024];
  if (!read_body(req, body, sizeof(body))) return httpd_resp_send_err(req, HTTPD_400_BAD_REQUEST, "Bad request");
  if (body[0]) {
    if (const char* e = save_form(body)) return httpd_resp_send_err(req, HTTPD_400_BAD_REQUEST, e);
  }
  g_upload_now = true;
  keep_image();
  httpd_resp_sendstr(req, "Saved, uploading now");
  vTaskDelay(pdMS_TO_TICKS(1000));
  esp_wifi_stop();
  // RTC data survives only a deep-sleep wake (esp_restart reloads it), so hop through deep sleep.
  esp_sleep_enable_timer_wakeup(1000000);
  esp_deep_sleep_start();
  return ESP_OK;
}

esp_err_t h_off(httpd_req_t* req) {
  httpd_resp_sendstr(req, "Turned off. Press RESET or power-cycle to wake.");
  vTaskDelay(pdMS_TO_TICKS(500));
  esp_wifi_stop();
  esp_sleep_disable_wakeup_source(ESP_SLEEP_WAKEUP_ALL);
  esp_deep_sleep_start();
  return ESP_OK;
}

esp_err_t h_factory(httpd_req_t* req) {
  if (settings_erase() != ESP_OK) return httpd_resp_send_err(req, HTTPD_500_INTERNAL_SERVER_ERROR, "Erase failed");
  httpd_resp_sendstr(req, "Factory reset, restarting");
  keep_image();
  restart_soon();
  return ESP_OK;
}

esp_err_t h_ota(httpd_req_t* req) {
  s_ota_busy = true;
  char* buf = static_cast<char*>(malloc(4096));
  esp_err_t err = buf ? ota_begin_stream() : ESP_ERR_NO_MEM;
  size_t left = req->content_len;
  int timeouts = 0;
  if (left == 0) err = ESP_ERR_INVALID_SIZE;
  while (err == ESP_OK && left > 0) {
    int r = httpd_req_recv(req, buf, std::min<size_t>(left, 4096));
    if (r == HTTPD_SOCK_ERR_TIMEOUT && ++timeouts < 5) continue;
    if (r <= 0) {
      err = ESP_FAIL;
      break;
    }
    timeouts = 0;
    err = ota_write(buf, r);
    left -= r;
  }
  free(buf);
  if (err == ESP_OK) err = ota_finish();
  else ota_abort();
  s_ota_busy = false;
  if (err != ESP_OK) {
    ESP_LOGE(TAG, "upload OTA: %s", esp_err_to_name(err));
    return httpd_resp_send_err(req, HTTPD_500_INTERNAL_SERVER_ERROR, "Update failed (bad image or upload error)");
  }
  ota_set_pending();
  httpd_resp_sendstr(req, "Update OK, restarting");
  restart_soon();
  return ESP_OK;
}

esp_err_t h_ota_url(httpd_req_t* req) {
  char body[768];
  if (!read_body(req, body, sizeof(body))) return httpd_resp_send_err(req, HTTPD_400_BAD_REQUEST, "Bad request");
  const char* url = "";
  const char* sha = "";
  for_each_field(body, [&](const char* k, const char* v) {
    if (!strcmp(k, "url")) url = v;
    else if (!strcmp(k, "sha")) sha = v;
  });
  if (!ota_url_ok(url, sha))
    return httpd_resp_send_err(req, HTTPD_400_BAD_REQUEST, "Need an https:// URL, or http:// with a 64-hex SHA-256");
  s_ota_busy = true;
  wifi_ap_record_t ap;
  int rssi = 0;
  esp_err_t err = ESP_OK;
  if (esp_wifi_sta_get_ap_info(&ap) != ESP_OK) err = net_sta_join(*s_settings, 10000, rssi);
  if (err != ESP_OK) {
    s_ota_busy = false;
    return httpd_resp_send_err(req, HTTPD_500_INTERNAL_SERVER_ERROR, "Could not join the saved Wi-Fi network");
  }
  err = ota_from_url(url, sha);
  s_ota_busy = false;
  if (err != ESP_OK) {
    const char* msg = err == ESP_ERR_INVALID_CRC ? "SHA-256 mismatch" : "Download or image failed";
    return httpd_resp_send_err(req, HTTPD_500_INTERNAL_SERVER_ERROR, msg);
  }
  ota_set_pending();
  httpd_resp_sendstr(req, "Update OK, restarting");
  restart_soon();
  return ESP_OK;
}

esp_err_t h_404(httpd_req_t* req, httpd_err_code_t) {
  httpd_resp_set_status(req, "302 Found");
  httpd_resp_set_hdr(req, "Location", "/");
  // iOS needs a body to detect the captive portal.
  return httpd_resp_sendstr(req, "Redirect to the captive portal");
}

httpd_handle_t start_httpd() {
  httpd_config_t cfg = HTTPD_DEFAULT_CONFIG();
  cfg.max_uri_handlers = 12;
  cfg.max_open_sockets = 4;
  cfg.lru_purge_enable = true;
  cfg.stack_size = 10240;  // /ota-url runs TLS + OTA in the server task
  httpd_handle_t h = nullptr;
  if (httpd_start(&h, &cfg) != ESP_OK) return nullptr;
  struct Route {
    const char* uri;
    httpd_method_t method;
    esp_err_t (*fn)(httpd_req_t*);
  };
  static const Route routes[] = {
      {"/", HTTP_GET, h_root},          {"/settings.json", HTTP_GET, h_settings},
      {"/scan", HTTP_GET, h_scan},      {"/save", HTTP_POST, h_save},
      {"/restart", HTTP_POST, h_restart}, {"/upload-now", HTTP_POST, h_upload_now},
      {"/off", HTTP_POST, h_off},       {"/factory", HTTP_POST, h_factory},
      {"/ota", HTTP_POST, h_ota},       {"/ota-url", HTTP_POST, h_ota_url},
  };
  for (const Route& r : routes) {
    httpd_uri_t u = {};
    u.uri = r.uri;
    u.method = r.method;
    u.handler = r.fn;
    httpd_register_uri_handler(h, &u);
  }
  httpd_register_err_handler(h, HTTPD_404_NOT_FOUND, h_404);
  return h;
}
}  // namespace

void portal_run(Settings& s, uint32_t timeout_s) {
  s_settings = &s;
  esp_log_level_set("httpd_uri", ESP_LOG_ERROR);
  esp_log_level_set("httpd_txrx", ESP_LOG_ERROR);
  esp_log_level_set("httpd_parse", ESP_LOG_ERROR);

  static bool ap_netif_done = false;
  if (!ap_netif_done) {
    esp_netif_create_default_wifi_ap();
    ap_netif_done = true;
  }
  net_sta_netif();
  uint8_t mac[6] = {};
  esp_read_mac(mac, ESP_MAC_WIFI_STA);
  wifi_config_t ap = {};
  int n = snprintf(reinterpret_cast<char*>(ap.ap.ssid), sizeof(ap.ap.ssid), "AirTracker-%02X%02X", mac[4], mac[5]);
  ap.ap.ssid_len = n;
  ap.ap.authmode = WIFI_AUTH_OPEN;
  ap.ap.max_connection = 2;
  ap.ap.channel = 1;
  wifi_init_config_t wcfg = WIFI_INIT_CONFIG_DEFAULT();
  esp_err_t err = esp_wifi_init(&wcfg);
  if (err == ESP_OK) err = esp_wifi_set_storage(WIFI_STORAGE_RAM);
  if (err == ESP_OK) err = esp_wifi_set_mode(WIFI_MODE_APSTA);
  if (err == ESP_OK) err = esp_wifi_set_config(WIFI_IF_AP, &ap);
  if (err == ESP_OK) err = esp_wifi_start();
  if (err != ESP_OK) {
    ESP_LOGE(TAG, "wifi AP start: %s", esp_err_to_name(err));
    esp_wifi_deinit();
    return;
  }
  ESP_LOGI(TAG, "AP %s up, timeout %u s", reinterpret_cast<char*>(ap.ap.ssid), (unsigned)timeout_s);

  httpd_handle_t httpd = start_httpd();
  if (!httpd) ESP_LOGE(TAG, "httpd start failed");
  dns_server_config_t dns_cfg = {};
  dns_cfg.num_of_entries = 1;
  dns_cfg.item[0].name = "*";  // answer every A query
  dns_cfg.item[0].if_key = "WIFI_AP_DEF";
  dns_server_handle_t dns = start_dns_server(&dns_cfg);

  int64_t end_us = esp_timer_get_time() + int64_t(timeout_s) * 1000000;
  for (;;) {
    int64_t now = esp_timer_get_time();
    if (s_ota_busy) end_us = std::max(end_us, now + int64_t(60) * 1000000);
    if (now >= end_us) break;
    vTaskDelay(pdMS_TO_TICKS(500));
  }
  ESP_LOGI(TAG, "timeout, closing portal");
  if (httpd) httpd_stop(httpd);
  if (dns) stop_dns_server(dns);
  esp_wifi_stop();
  esp_wifi_deinit();
}
}  // namespace air
