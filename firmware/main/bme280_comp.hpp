#pragma once
#include <cstdint>

namespace air {

struct Bme280Calib {
  uint16_t T1; int16_t T2, T3;
  uint16_t P1; int16_t P2, P3, P4, P5, P6, P7, P8, P9;
  uint8_t H1; int16_t H2; uint8_t H3; int16_t H4, H5; int8_t H6;
};

// c1 = regs 0x88..0xA1 (26 bytes), c2 = regs 0xE1..0xE7 (7 bytes).
Bme280Calib bme280_parse_calib(const uint8_t c1[26], const uint8_t c2[7]);
int32_t bme280_comp_t(const Bme280Calib&, int32_t adc_t, int32_t& t_fine);  // 0.01 degC
uint32_t bme280_comp_p(const Bme280Calib&, int32_t adc_p, int32_t t_fine);  // Pa*256, 0 if div0
uint32_t bme280_comp_h(const Bme280Calib&, int32_t adc_h, int32_t t_fine);  // %RH*1024

}  // namespace air
