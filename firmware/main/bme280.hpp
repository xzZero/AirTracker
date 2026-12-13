#pragma once
#include <cstdint>
#include "esp_err.h"
#include "driver/i2c_master.h"
#include "bme280_comp.hpp"

namespace air {
class Bme280 {
 public:
  esp_err_t init();  // probe 0x77 then 0x76, check id 0x60, read calibration
  // Forced-mode single measurement; ESP_ERR_INVALID_RESPONSE if a channel reads "skipped".
  esp_err_t read_forced(int32_t& adc_t, int32_t& adc_p, int32_t& adc_h);
  const Bme280Calib& calib() const { return calib_; }
  void deinit();  // releases bus and pins

 private:
  esp_err_t write_reg(uint8_t reg, uint8_t val);
  esp_err_t read_regs(uint8_t reg, uint8_t* buf, size_t n);

  i2c_master_bus_handle_t bus_ = nullptr;
  i2c_master_dev_handle_t dev_ = nullptr;
  Bme280Calib calib_{};
};
}  // namespace air
