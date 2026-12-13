// AirTracker node: wake, sample, maybe upload, deep sleep.
#include <cmath>
#include <cstdio>
#include <cstring>
#include <ctime>

#include "cJSON.h"
#include "driver/gpio.h"
#include "esp_app_desc.h"
#include "esp_event.h"
#include "esp_log.h"
#include "esp_mac.h"
#include "esp_netif.h"
#include "esp_pm.h"
#include "esp_random.h"
#include "esp_sleep.h"
#include "esp_system.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "nvs_flash.h"

#include "board.hpp"
#include "bme280.hpp"
#include "bme280_comp.hpp"
#include "filter.hpp"
#include "net.hpp"
#include "ota.hpp"
#include "payload.hpp"
#include "portal.hpp"
#include "sample_buf.hpp"
#include "sched.hpp"
#include "settings.hpp"
#include "settings_validate.hpp"

namespace air {
namespace {

const char* TAG = "main";

constexpr uint32_t kPortalTimeoutS = 600;
constexpr uint32_t kSampleWatchdogMs = 5000;
constexpr uint32_t kUploadWatchdogMs = 30000;
constexpr uint32_t kOtaWatchdogMs = 180000;
constexpr uint32_t kWifiTimeoutMs = 10000;
constexpr uint16_t kMaxPerPost = 100;
constexpr int kVerifyTries = 3;
constexpr uint32_t kVerifyRetryMs = 20000;

// State kept across deep sleep. Reset on every other kind of boot.
RTC_DATA_ATTR SampleBuf<kSbufCap> s_buf;
RTC_DATA_ATTR FilterState s_filter;
RTC_DATA_ATTR SchedState s_sched;
RTC_DATA_ATTR uint32_t s_seq;
RTC_DATA_ATTR uint32_t s_boot_id;
RTC_DATA_ATTR uint32_t s_last_sample_ts;
RTC_DATA_ATTR bool s_sensor_ok;
RTC_DATA_ATTR char s_ota_result[24];  // result waiting to be reported ("" = none)
RTC_DATA_ATTR char s_fw_tag[17];       // image that owns this RTC state
RTC_DATA_ATTR bool s_ota_trying;       // set while run_ota downloads; still set = watchdog cut it

char s_payload[8192];
char s_reply[768];
esp_timer_handle_t s_watchdog;
int64_t s_wake_us;
bool s_verify_pending;  // running image is pending-verify: a stuck cycle must restart (rollback)

uint32_t now_s() { return static_cast<uint32_t>(time(nullptr)); }

void deep_sleep_ms(uint64_t ms) {
  ESP_LOGI(TAG, "sleep %llu ms", ms);
  esp_sleep_enable_timer_wakeup(ms * 1000ULL);
  esp_deep_sleep_start();
}

void watchdog_fire(void*) {
  ESP_LOGE(TAG, "cycle watchdog expired");
  if (s_verify_pending) esp_restart();  // full bootloader pass rolls the unverified image back
  deep_sleep_ms(1000);
}

void watchdog_arm(uint32_t ms) {
  if (!s_watchdog) {
    const esp_timer_create_args_t args = {.callback = watchdog_fire, .arg = nullptr,
                                          .dispatch_method = ESP_TIMER_TASK,
                                          .name = "cycle_wd", .skip_unhandled_events = true};
    esp_timer_create(&args, &s_watchdog);
  }
  esp_timer_stop(s_watchdog);
  esp_timer_start_once(s_watchdog, static_cast<uint64_t>(ms) * 1000ULL);
}

// After an OTA or a rollback the RTC layout may differ: treat that wake as a cold boot.
bool rtc_state_is_ours() {
  char tag[17];
  esp_app_get_elf_sha256(tag, sizeof(tag));
  bool same = strncmp(tag, s_fw_tag, sizeof(tag)) == 0;
  strlcpy(s_fw_tag, tag, sizeof(s_fw_tag));
  return same;
}

void reset_rtc_state() {
  s_buf.count = 0;
  s_filter = FilterState{};
  s_filter.last = Reading{NAN, NAN, NAN};
  s_sched = SchedState{};
  s_seq = 0;
  s_last_sample_ts = 0;
  s_sensor_ok = false;
  s_ota_result[0] = '\0';
  s_ota_trying = false;
  s_boot_id = esp_random();
}

bool jumper_fitted() {
  gpio_config_t io = {};
  io.pin_bit_mask = 1ULL << kJumper;
  io.mode = GPIO_MODE_INPUT;
  io.pull_up_en = GPIO_PULLUP_ENABLE;
  gpio_config(&io);
  vTaskDelay(pdMS_TO_TICKS(5));
  bool low = gpio_get_level(kJumper) == 0;
  gpio_reset_pin(kJumper);
  gpio_pullup_dis(kJumper);  // reset_pin enables the pull-up: no current through a fitted jumper while asleep
  return low;
}

void node_id(char* out, size_t len) {
  uint8_t mac[6] = {};
  esp_read_mac(mac, ESP_MAC_WIFI_STA);
  snprintf(out, len, "%s%02x%02x%02x", kIdPrefix, mac[3], mac[4], mac[5]);
}

void sample_cycle(uint32_t sample_s) {
  Bme280 bme;
  Reading reads[5];
  int good = 0;
  bool init_ok = bme.init() == ESP_OK;
  if (init_ok) {
    for (auto& r : reads) {
      int32_t at = 0, ap = 0, ah = 0;
      r = Reading{NAN, NAN, NAN};
      if (bme.read_forced(at, ap, ah) != ESP_OK) continue;
      filter_note_raw(s_filter, at, ap, ah);
      int32_t t_fine = 0;
      const Bme280Calib& c = bme.calib();
      r.t = bme280_comp_t(c, at, t_fine) / 100.0f;
      r.p = bme280_comp_p(c, ap, t_fine) / 25600.0f;  // Pa*256 -> hPa
      r.h = bme280_comp_h(c, ah, t_fine) / 1024.0f;
      good++;
    }
  }
  bme.deinit();
  s_sensor_ok = good > 0 && !filter_stuck(s_filter);
  if (!init_ok) ESP_LOGW(TAG, "sensor missing");
  if (good == 0) return;

  uint32_t now = now_s();
  uint32_t dt = s_last_sample_ts ? now - s_last_sample_ts : sample_s;
  Reading out{};
  if (filter_apply(s_filter, median5(reads), dt, out)) {
    s_buf.push(sample_from(out, now, s_seq++));
    s_last_sample_ts = now;
    ESP_LOGI(TAG, "sample t=%.2f h=%.2f p=%.2f (buffered %u)", out.t, out.h, out.p, s_buf.count);
  }
}

struct OtaRequest {
  char url[256];
  char sha[65];
};

// Reads {"ok":true,"ota":{"url":..,"sha256":..}}. Returns false unless ok is true.
bool parse_reply(const char* body, OtaRequest& ota) {
  ota.url[0] = ota.sha[0] = '\0';
  cJSON* root = cJSON_Parse(body);
  if (!root) return false;
  bool ok = cJSON_IsTrue(cJSON_GetObjectItem(root, "ok"));
  if (!ok) ESP_LOGW(TAG, "server rejected upload: %s", body);
  const cJSON* o = cJSON_GetObjectItem(root, "ota");
  if (ok && cJSON_IsObject(o)) {
    const cJSON* u = cJSON_GetObjectItem(o, "url");
    const cJSON* s = cJSON_GetObjectItem(o, "sha256");
    if (cJSON_IsString(u)) strlcpy(ota.url, u->valuestring, sizeof(ota.url));
    if (cJSON_IsString(s)) strlcpy(ota.sha, s->valuestring, sizeof(ota.sha));
  }
  cJSON_Delete(root);
  return ok;
}

// Sends the whole buffer (in chunks). Returns true when everything was accepted.
bool send_all(const Settings& st, const char* id, int rssi, OtaRequest& ota) {
  const esp_app_desc_t* app = esp_app_get_description();
  bool first = true;
  do {
    PayloadMeta m{};
    m.token = st.token;
    m.id = id;
    m.name = st.node_name[0] ? st.node_name : id;
    m.fw = app->version;
    m.ota_result = s_ota_result[0] ? s_ota_result : nullptr;
    m.rssi = rssi;
    m.sample_interval = st.sample_interval_s;
    m.upload_interval = st.upload_interval_s;
    m.glitches = s_filter.glitches;
    m.boot_id = s_boot_id;
    m.sensor_ok = s_sensor_ok;
    uint16_t n = s_buf.count < kMaxPerPost ? s_buf.count : kMaxPerPost;
    if (payload_build(s_payload, sizeof(s_payload), m, s_buf, n, now_s()) < 0) {
      ESP_LOGE(TAG, "payload too large");
      return false;
    }
    int status = 0;
    esp_err_t err = net_post(st.script_url, s_payload, s_reply, sizeof(s_reply), status);
    if (err != ESP_OK || status != 200 || !parse_reply(s_reply, ota)) {
      ESP_LOGW(TAG, "upload failed: %s status=%d", esp_err_to_name(err), status);
      return false;
    }
    ESP_LOGI(TAG, "uploaded %u samples", n);
    s_buf.drop_front(n);
    s_ota_result[0] = '\0';
    first = false;
  } while (s_buf.count > 0 || first);
  return true;
}

// One upload attempt incl. Wi-Fi. Returns true on success; fills ota when requested.
bool upload_once(const Settings& st, const char* id, OtaRequest& ota) {
  int rssi = 0;
  bool ok = false;
  if (net_connect(st, kWifiTimeoutMs, rssi) == ESP_OK) {
    ok = send_all(st, id, rssi, ota);
  } else {
    ESP_LOGW(TAG, "wifi connect failed");
  }
  if (!ok || !ota.url[0]) net_stop();  // keep Wi-Fi up only for a pending OTA download
  return ok;
}

void run_ota(const OtaRequest& ota) {
  ESP_LOGI(TAG, "OTA from %s", ota.url);
  watchdog_arm(kOtaWatchdogMs);
  s_ota_trying = true;
  esp_err_t err = ota_from_url(ota.url, ota.sha[0] ? ota.sha : nullptr);
  s_ota_trying = false;
  net_stop();
  if (err == ESP_OK) {
    ota_set_pending();
    ESP_LOGI(TAG, "OTA written, restarting");
    esp_restart();
  }
  strlcpy(s_ota_result, err == ESP_ERR_INVALID_CRC ? "failed:sha"
                        : err == ESP_ERR_INVALID_ARG ? "failed:url"
                                                     : "failed:download",
          sizeof(s_ota_result));
  ESP_LOGW(TAG, "OTA %s (%s)", s_ota_result, esp_err_to_name(err));
}

void init_system() {
  esp_err_t err = nvs_flash_init();
  if (err == ESP_ERR_NVS_NO_FREE_PAGES || err == ESP_ERR_NVS_NEW_VERSION_FOUND) {
    nvs_flash_erase();
    nvs_flash_init();
  }
  esp_netif_init();
  esp_event_loop_create_default();
  esp_pm_config_t pm = {};
  pm.max_freq_mhz = 160;
  pm.min_freq_mhz = 80;
  pm.light_sleep_enable = false;
  esp_pm_configure(&pm);
}

}  // namespace

void run() {
  s_wake_us = esp_timer_get_time();
  bool deep_wake = esp_sleep_get_wakeup_cause() == ESP_SLEEP_WAKEUP_TIMER;
  if (!rtc_state_is_ours()) deep_wake = false;
  if (!deep_wake) reset_rtc_state();
  if (s_ota_trying) {  // the OTA watchdog cut the last download short
    s_ota_trying = false;
    strlcpy(s_ota_result, "failed:timeout", sizeof(s_ota_result));
  }
  init_system();

  Settings st;
  settings_load(st);
  if (settings_apply_embedded(st)) ESP_LOGI(TAG, "applied embedded config.json");
  bool configured = settings_validate(st);

  char id[16];
  node_id(id, sizeof(id));
  bool pending_verify = ota_is_pending_verify();
  // A verified image (or the old one after a rollback) reports the OTA outcome.
  // g_upload_now: the portal may have marked the image valid just before its deep-sleep hop.
  if ((!deep_wake || g_upload_now) && !pending_verify) {
    if (const char* r = ota_take_result()) strlcpy(s_ota_result, r, sizeof(s_ota_result));
  }
  if (!deep_wake) {
    ESP_LOGI(TAG, "boot %s fw %s", id, esp_app_get_description()->version);
    if (jumper_fitted() || !configured) {
      if (pending_verify && !configured) {
        ota_mark_valid();  // nothing to verify against without credentials
        pending_verify = false;
        if (const char* r = ota_take_result()) strlcpy(s_ota_result, r, sizeof(s_ota_result));
      }
      ESP_LOGI(TAG, "setup portal (%s)", configured ? "jumper" : "not configured");
      portal_run(st, kPortalTimeoutS);  // returns only on timeout
      settings_load(st);
      configured = settings_validate(st);
    }
  }

  watchdog_arm(kSampleWatchdogMs);
  sample_cycle(st.sample_interval_s);

  uint32_t now = now_s();
  bool forced = g_upload_now;  // portal "Upload now" (set before a 1 s deep sleep)
  g_upload_now = false;
  if (configured && (forced || pending_verify || upload_due(s_sched, now))) {
    // Book a failure first so a watchdog abort (deep sleep, RTC kept) still backs off.
    const SchedState before = s_sched;
    on_upload_result(s_sched, now, false, st.upload_interval_s);
    s_verify_pending = pending_verify;
    // No OTA in a cycle that verifies an image or reports an OTA result: the server's
    // re-offer would re-flash the same image before "ok" ever reaches it.
    const bool may_ota = !pending_verify && !s_ota_result[0];
    watchdog_arm(kUploadWatchdogMs);
    OtaRequest ota{};
    bool ok = false;
    for (int i = 0; i < (pending_verify ? kVerifyTries : 1) && !ok; i++) {
      if (i > 0) {
        watchdog_arm(kVerifyRetryMs + kUploadWatchdogMs);
        vTaskDelay(pdMS_TO_TICKS(kVerifyRetryMs));
        watchdog_arm(kUploadWatchdogMs);
      }
      ok = upload_once(st, id, ota);
    }
    if (pending_verify && !ok) {
      ESP_LOGE(TAG, "new firmware failed verification, restarting to roll back");
      esp_restart();
    }
    if (ok && pending_verify) {
      ota_mark_valid();
      s_verify_pending = false;
      if (const char* r = ota_take_result()) strlcpy(s_ota_result, r, sizeof(s_ota_result));
      ESP_LOGI(TAG, "new firmware verified");
    }
    s_sched = before;
    on_upload_result(s_sched, now_s(), ok, st.upload_interval_s);
    if (ok && ota.url[0]) {
      if (may_ota) run_ota(ota);  // restarts on success
      else net_stop();            // upload_once left Wi-Fi up for the download
    }
  }

  uint32_t awake_ms = static_cast<uint32_t>((esp_timer_get_time() - s_wake_us) / 1000);
  deep_sleep_ms(sleep_ms(awake_ms, st.sample_interval_s));
}

}  // namespace air

extern "C" void app_main(void) { air::run(); }
