#include "ota.hpp"

#include <cstdlib>
#include <cstring>

#include "esp_crt_bundle.h"
#include "esp_http_client.h"
#include "esp_log.h"
#include "esp_ota_ops.h"
#include "mbedtls/sha256.h"
#include "nvs.h"

namespace air {
namespace {
const char* TAG = "ota";
constexpr const char* kNs = "air";
esp_ota_handle_t s_handle;
const esp_partition_t* s_part;

bool is_redirect(int status) {
  return status == 301 || status == 302 || status == 303 || status == 307 || status == 308;
}
}  // namespace

esp_err_t ota_begin_stream() {
  ota_abort();
  s_part = esp_ota_get_next_update_partition(nullptr);
  if (!s_part) return ESP_ERR_NOT_FOUND;
  esp_err_t err = esp_ota_begin(s_part, OTA_WITH_SEQUENTIAL_WRITES, &s_handle);
  if (err != ESP_OK) {
    s_handle = 0;
    ESP_LOGE(TAG, "begin: %s", esp_err_to_name(err));
  } else {
    ESP_LOGI(TAG, "writing to %s", s_part->label);
  }
  return err;
}

esp_err_t ota_write(const void* data, size_t len) {
  if (!s_handle) return ESP_ERR_INVALID_STATE;
  esp_err_t err = esp_ota_write(s_handle, data, len);
  if (err != ESP_OK) {
    ESP_LOGE(TAG, "write: %s", esp_err_to_name(err));
    ota_abort();
  }
  return err;
}

esp_err_t ota_finish() {
  if (!s_handle) return ESP_ERR_INVALID_STATE;
  esp_err_t err = esp_ota_end(s_handle);  // frees the handle whatever the result
  s_handle = 0;
  if (err == ESP_OK) err = esp_ota_set_boot_partition(s_part);
  if (err != ESP_OK) ESP_LOGE(TAG, "finish: %s", esp_err_to_name(err));
  else ESP_LOGI(TAG, "boot partition set to %s", s_part->label);
  return err;
}

void ota_abort() {
  if (s_handle) esp_ota_abort(s_handle);
  s_handle = 0;
}

esp_err_t ota_from_url(const char* url, const char* sha256_hex) {
  if (!ota_url_ok(url, sha256_hex)) return ESP_ERR_INVALID_ARG;
  const bool check_sha = sha256_hex && sha256_hex[0];
  esp_http_client_config_t cfg = {};
  cfg.url = url;
  cfg.timeout_ms = 15000;
  cfg.buffer_size = 4096;  // long redirect Location headers (Drive, GitHub) overflow 512 B
  cfg.buffer_size_tx = 2048;
  cfg.disable_auto_redirect = true;  // redirects handled below so the open/read flow works
  cfg.crt_bundle_attach = esp_crt_bundle_attach;  // unused for http://, needed if it redirects to https
  esp_http_client_handle_t c = esp_http_client_init(&cfg);
  if (!c) return ESP_ERR_NO_MEM;

  esp_err_t err = ESP_FAIL;
  int status = 0;
  for (int hop = 0; hop < 5; ++hop) {
    err = esp_http_client_open(c, 0);
    if (err != ESP_OK) break;
    if (esp_http_client_fetch_headers(c) < 0) {
      err = ESP_FAIL;
      break;
    }
    status = esp_http_client_get_status_code(c);
    if (!is_redirect(status)) break;
    err = esp_http_client_set_redirection(c);
    if (err != ESP_OK) break;
    esp_http_client_close(c);  // drop the redirect body; open() reconnects to the new URL
  }
  if (err == ESP_OK && status != 200) {
    ESP_LOGE(TAG, "download HTTP %d", status);
    err = ESP_FAIL;
  }

  uint8_t* buf = nullptr;
  mbedtls_sha256_context sha;
  mbedtls_sha256_init(&sha);
  if (err == ESP_OK) {
    buf = static_cast<uint8_t*>(malloc(4096));
    err = buf ? ota_begin_stream() : ESP_ERR_NO_MEM;
  }
  if (err == ESP_OK) {
    mbedtls_sha256_starts(&sha, 0);
    size_t total = 0;
    for (;;) {
      int n = esp_http_client_read(c, reinterpret_cast<char*>(buf), 4096);
      if (n < 0) {
        err = ESP_FAIL;
        break;
      }
      if (n == 0) {
        if (!esp_http_client_is_complete_data_received(c)) err = ESP_FAIL;
        break;
      }
      mbedtls_sha256_update(&sha, buf, n);
      err = ota_write(buf, n);
      if (err != ESP_OK) break;
      total += n;
    }
    ESP_LOGI(TAG, "downloaded %u bytes", (unsigned)total);
    if (err == ESP_OK && check_sha) {
      uint8_t digest[32];
      mbedtls_sha256_finish(&sha, digest);
      if (!sha256_hex_equal(digest, sha256_hex)) {
        ESP_LOGE(TAG, "SHA-256 mismatch");
        err = ESP_ERR_INVALID_CRC;
      }
    }
    if (err == ESP_OK) err = ota_finish();
    else ota_abort();
  }
  mbedtls_sha256_free(&sha);
  free(buf);
  esp_http_client_close(c);
  esp_http_client_cleanup(c);
  if (err != ESP_OK) ESP_LOGE(TAG, "ota_from_url: %s", esp_err_to_name(err));
  return err;
}

bool ota_is_pending_verify() {
  esp_ota_img_states_t st;
  return esp_ota_get_state_partition(esp_ota_get_running_partition(), &st) == ESP_OK &&
         st == ESP_OTA_IMG_PENDING_VERIFY;
}

void ota_mark_valid() {
  esp_err_t err = esp_ota_mark_app_valid_cancel_rollback();
  ESP_LOGI(TAG, "mark valid: %s", esp_err_to_name(err));
}

void ota_set_pending() {
  nvs_handle_t h;
  if (nvs_open(kNs, NVS_READWRITE, &h) != ESP_OK) return;
  nvs_set_u8(h, "ota_pending", 1);
  nvs_set_str(h, "ota_target", esp_ota_get_boot_partition()->label);
  nvs_commit(h);
  nvs_close(h);
}

const char* ota_take_result() {
  nvs_handle_t h;
  if (nvs_open(kNs, NVS_READWRITE, &h) != ESP_OK) return nullptr;
  uint8_t pending = 0;
  const char* result = nullptr;
  if (nvs_get_u8(h, "ota_pending", &pending) == ESP_OK && pending) {
    char target[17] = {};
    size_t len = sizeof(target);
    nvs_get_str(h, "ota_target", target, &len);
    result = strcmp(esp_ota_get_running_partition()->label, target) == 0 ? "ok" : "failed:rollback";
    nvs_erase_key(h, "ota_pending");
    nvs_erase_key(h, "ota_target");
    nvs_commit(h);
    ESP_LOGI(TAG, "OTA result: %s", result);
  }
  nvs_close(h);
  return result;
}
}  // namespace air
