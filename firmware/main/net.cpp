#include "net.hpp"

#include <cstring>
#include <strings.h>

#include "esp_attr.h"
#include "esp_crt_bundle.h"
#include "esp_event.h"
#include "esp_http_client.h"
#include "esp_log.h"
#include "esp_netif.h"
#include "esp_timer.h"
#include "esp_wifi.h"
#include "freertos/FreeRTOS.h"
#include "freertos/event_groups.h"

namespace air {
namespace {
const char* TAG = "net";

struct WifiCache {
  uint8_t bssid[6];
  uint8_t channel;
  bool valid;
};
RTC_DATA_ATTR WifiCache s_cache;

constexpr EventBits_t kGotIp = BIT0;
constexpr EventBits_t kFailed = BIT1;
EventGroupHandle_t s_events;

void on_event(void*, esp_event_base_t base, int32_t id, void*) {
  if (base == WIFI_EVENT && id == WIFI_EVENT_STA_DISCONNECTED) xEventGroupSetBits(s_events, kFailed);
  if (base == IP_EVENT && id == IP_EVENT_STA_GOT_IP) xEventGroupSetBits(s_events, kGotIp);
}

struct HeaderCtx {
  char* location;
  size_t cap;
};

esp_err_t on_http(esp_http_client_event_t* e) {
  if (e->event_id == HTTP_EVENT_ON_HEADER && e->user_data && strcasecmp(e->header_key, "Location") == 0) {
    auto* ctx = static_cast<HeaderCtx*>(e->user_data);
    if (strlcpy(ctx->location, e->header_value, ctx->cap) >= ctx->cap) {
      ESP_LOGW(TAG, "Location too long");
      ctx->location[0] = 0;
    }
  }
  return ESP_OK;
}

// One request: POST body (if body) else GET. Reads the response body into reply.
esp_err_t request(const char* url, const char* body, char* reply, size_t reply_len, int& status,
                  HeaderCtx* hdr) {
  esp_http_client_config_t cfg = {};
  cfg.url = url;
  cfg.method = body ? HTTP_METHOD_POST : HTTP_METHOD_GET;
  cfg.timeout_ms = 10000;
  // Google's redirect Location and the echo GET line far exceed the 512-byte defaults.
  cfg.buffer_size = 4096;
  cfg.buffer_size_tx = 2048;
  cfg.disable_auto_redirect = true;
  cfg.crt_bundle_attach = esp_crt_bundle_attach;
  cfg.event_handler = on_http;
  cfg.user_data = hdr;
  esp_http_client_handle_t c = esp_http_client_init(&cfg);
  if (!c) return ESP_ERR_NO_MEM;
  int len = body ? (int)strlen(body) : 0;
  if (body) esp_http_client_set_header(c, "Content-Type", "application/json");
  esp_err_t err = esp_http_client_open(c, len);
  if (err == ESP_OK && len > 0 && esp_http_client_write(c, body, len) != len) err = ESP_FAIL;
  if (err == ESP_OK && esp_http_client_fetch_headers(c) < 0) err = ESP_FAIL;
  if (err == ESP_OK) {
    status = esp_http_client_get_status_code(c);
    if (reply && reply_len > 0) {
      int n = esp_http_client_read_response(c, reply, (int)reply_len - 1);
      reply[n > 0 ? n : 0] = 0;
    }
  } else {
    ESP_LOGW(TAG, "%s %s failed: %s", body ? "POST" : "GET", url, esp_err_to_name(err));
  }
  esp_http_client_close(c);
  esp_http_client_cleanup(c);
  return err;
}
}  // namespace

void net_sta_netif() {
  static bool done = false;
  if (done) return;
  done = true;
  s_events = xEventGroupCreate();
  esp_netif_create_default_wifi_sta();
  esp_event_handler_instance_register(WIFI_EVENT, WIFI_EVENT_STA_DISCONNECTED, on_event, nullptr, nullptr);
  esp_event_handler_instance_register(IP_EVENT, IP_EVENT_STA_GOT_IP, on_event, nullptr, nullptr);
}

esp_err_t net_sta_join(const Settings& s, uint32_t timeout_ms, int& rssi) {
  const int64_t end_us = esp_timer_get_time() + int64_t(timeout_ms) * 1000;
  wifi_config_t wc = {};
  strlcpy(reinterpret_cast<char*>(wc.sta.ssid), s.wifi_ssid, sizeof(wc.sta.ssid));
  strlcpy(reinterpret_cast<char*>(wc.sta.password), s.wifi_password, sizeof(wc.sta.password));
  bool use_cache = s_cache.valid;
  for (;;) {
    wc.sta.bssid_set = use_cache;
    if (use_cache) memcpy(wc.sta.bssid, s_cache.bssid, sizeof(wc.sta.bssid));
    wc.sta.channel = use_cache ? s_cache.channel : 0;
    esp_err_t err = esp_wifi_set_config(WIFI_IF_STA, &wc);
    if (err != ESP_OK) return err;
    xEventGroupClearBits(s_events, kGotIp | kFailed);
    err = esp_wifi_connect();
    if (err != ESP_OK) return err;
    int64_t left_ms = (end_us - esp_timer_get_time()) / 1000;
    if (left_ms <= 0) break;
    EventBits_t bits = xEventGroupWaitBits(s_events, kGotIp | kFailed, pdTRUE, pdFALSE,
                                           pdMS_TO_TICKS(left_ms) + 1);
    if (bits & kGotIp) {
      wifi_ap_record_t ap;
      if (esp_wifi_sta_get_ap_info(&ap) == ESP_OK) {
        rssi = ap.rssi;
        memcpy(s_cache.bssid, ap.bssid, sizeof(s_cache.bssid));
        s_cache.channel = ap.primary;
        s_cache.valid = true;
      }
      ESP_LOGI(TAG, "connected, rssi %d, ch %d%s", rssi, (int)s_cache.channel, use_cache ? " (cached)" : "");
      return ESP_OK;
    }
    if (!(bits & kFailed)) break;  // timed out
    if (use_cache) {
      ESP_LOGW(TAG, "cached BSSID failed, full scan");
      s_cache.valid = false;
      use_cache = false;
    }
  }
  ESP_LOGW(TAG, "connect to '%s' timed out", s.wifi_ssid);
  esp_wifi_disconnect();
  return ESP_ERR_TIMEOUT;
}

esp_err_t net_connect(const Settings& s, uint32_t timeout_ms, int& rssi) {
  net_sta_netif();
  wifi_init_config_t cfg = WIFI_INIT_CONFIG_DEFAULT();
  esp_err_t err = esp_wifi_init(&cfg);
  if (err == ESP_OK) err = esp_wifi_set_storage(WIFI_STORAGE_RAM);
  if (err == ESP_OK) err = esp_wifi_set_mode(WIFI_MODE_STA);
  if (err == ESP_OK) err = esp_wifi_start();
  if (err != ESP_OK) {
    ESP_LOGE(TAG, "wifi start: %s", esp_err_to_name(err));
    return err;
  }
  return net_sta_join(s, timeout_ms, rssi);
}

esp_err_t net_post(const char* url, const char* body, char* reply, size_t reply_len, int& status) {
  static char location[1024];
  HeaderCtx hdr{location, sizeof(location)};
  location[0] = 0;
  status = 0;
  if (reply && reply_len) reply[0] = 0;
  esp_err_t err = request(url, body, reply, reply_len, status, &hdr);
  if (err != ESP_OK) return err;
  bool redirect = status == 301 || status == 302 || status == 303 || status == 307;
  if (!redirect || !location[0]) return ESP_OK;
  int get_status = 0;
  // A failed GET still leaves the POST delivered: keep status 302 with an empty reply.
  if (request(location, nullptr, reply, reply_len, get_status, nullptr) == ESP_OK) status = get_status;
  else if (reply && reply_len) reply[0] = 0;
  return ESP_OK;
}

void net_stop() {
  esp_wifi_disconnect();
  esp_wifi_stop();
  esp_wifi_deinit();
}
}  // namespace air
