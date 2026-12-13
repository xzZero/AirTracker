#include "bme280.hpp"
#include "board.hpp"
#include "esp_sleep.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

namespace air {
namespace {
constexpr int kTimeoutMs = 50;
constexpr uint8_t kRegId = 0xD0, kRegCtrlHum = 0xF2, kRegStatus = 0xF3, kRegCtrlMeas = 0xF4,
                  kRegConfig = 0xF5, kRegData = 0xF7;
}  // namespace

esp_err_t Bme280::write_reg(uint8_t reg, uint8_t val) {
  const uint8_t b[2] = {reg, val};
  return i2c_master_transmit(dev_, b, 2, kTimeoutMs);
}

esp_err_t Bme280::read_regs(uint8_t reg, uint8_t* buf, size_t n) {
  return i2c_master_transmit_receive(dev_, &reg, 1, buf, n, kTimeoutMs);
}

esp_err_t Bme280::init() {
  deinit();
  i2c_master_bus_config_t bc = {};
  bc.i2c_port = -1;
  bc.sda_io_num = kSda;
  bc.scl_io_num = kScl;
  bc.clk_source = I2C_CLK_SRC_DEFAULT;
  bc.glitch_ignore_cnt = 7;
  bc.flags.enable_internal_pullup = 1;  // board has external pull-ups; harmless extra
  esp_err_t e = i2c_new_master_bus(&bc, &bus_);
  if (e != ESP_OK) {
    bus_ = nullptr;
    return e;
  }

  uint16_t addr = 0;
  static constexpr uint16_t kAddrs[] = {0x77, 0x76};
  for (uint16_t a : kAddrs) {
    if (i2c_master_probe(bus_, a, kTimeoutMs) == ESP_OK) {
      addr = a;
      break;
    }
  }
  if (!addr) {
    deinit();
    return ESP_ERR_NOT_FOUND;
  }

  i2c_device_config_t dc = {};
  dc.dev_addr_length = I2C_ADDR_BIT_LEN_7;
  dc.device_address = addr;
  dc.scl_speed_hz = 100000;
  e = i2c_master_bus_add_device(bus_, &dc, &dev_);
  if (e != ESP_OK) {
    dev_ = nullptr;
    deinit();
    return e;
  }

  uint8_t id = 0, c1[26], c2[7];
  e = read_regs(kRegId, &id, 1);
  if (e == ESP_OK && id != 0x60) e = ESP_ERR_INVALID_RESPONSE;
  if (e == ESP_OK) e = read_regs(0x88, c1, sizeof(c1));
  if (e == ESP_OK) e = read_regs(0xE1, c2, sizeof(c2));
  if (e != ESP_OK) {
    deinit();
    return e;
  }
  calib_ = bme280_parse_calib(c1, c2);
  return ESP_OK;
}

esp_err_t Bme280::read_forced(int32_t& adc_t, int32_t& adc_p, int32_t& adc_h) {
  if (!dev_) return ESP_ERR_INVALID_STATE;
  // ctrl_hum only takes effect after a ctrl_meas write, so it goes first.
  esp_err_t e = write_reg(kRegCtrlHum, 0x04);  // humidity x8
  if (e == ESP_OK) e = write_reg(kRegConfig, 0x00);
  if (e == ESP_OK) e = write_reg(kRegCtrlMeas, 0x92);  // T x8, P x8, forced
  if (e != ESP_OK) return e;

  esp_sleep_enable_timer_wakeup(60000);
  if (esp_light_sleep_start() != ESP_OK) vTaskDelay(pdMS_TO_TICKS(60));
  for (int i = 0; i < 20; i++) {
    uint8_t st = 0;
    if (read_regs(kRegStatus, &st, 1) != ESP_OK || !(st & 0x08)) break;
    vTaskDelay(1);
  }

  uint8_t d[8];
  e = read_regs(kRegData, d, sizeof(d));
  if (e != ESP_OK) return e;
  adc_p = ((int32_t)d[0] << 12) | ((int32_t)d[1] << 4) | (d[2] >> 4);
  adc_t = ((int32_t)d[3] << 12) | ((int32_t)d[4] << 4) | (d[5] >> 4);
  adc_h = ((int32_t)d[6] << 8) | d[7];
  if (adc_t == 0x80000 || adc_p == 0x80000 || adc_h == 0x8000) return ESP_ERR_INVALID_RESPONSE;
  return ESP_OK;
}

void Bme280::deinit() {
  if (dev_) i2c_master_bus_rm_device(dev_);
  if (bus_) i2c_del_master_bus(bus_);
  dev_ = nullptr;
  bus_ = nullptr;
}

}  // namespace air
