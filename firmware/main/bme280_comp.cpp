#include "bme280_comp.hpp"

namespace air {

static uint16_t u16(const uint8_t* p) { return (uint16_t)(p[0] | (p[1] << 8)); }
static int16_t s16(const uint8_t* p) { return (int16_t)u16(p); }

Bme280Calib bme280_parse_calib(const uint8_t c1[26], const uint8_t c2[7]) {
  Bme280Calib c;
  c.T1 = u16(c1 + 0);  c.T2 = s16(c1 + 2);  c.T3 = s16(c1 + 4);
  c.P1 = u16(c1 + 6);  c.P2 = s16(c1 + 8);  c.P3 = s16(c1 + 10);
  c.P4 = s16(c1 + 12); c.P5 = s16(c1 + 14); c.P6 = s16(c1 + 16);
  c.P7 = s16(c1 + 18); c.P8 = s16(c1 + 20); c.P9 = s16(c1 + 22);
  c.H1 = c1[25];  // 0xA1 (0xA0 unused)
  c.H2 = s16(c2 + 0);
  c.H3 = c2[2];
  // Multiply instead of shifting so the signed top byte stays well-defined.
  c.H4 = (int16_t)((int8_t)c2[3] * 16 + (c2[4] & 0x0F));
  c.H5 = (int16_t)((int8_t)c2[5] * 16 + (c2[4] >> 4));
  c.H6 = (int8_t)c2[6];
  return c;
}

int32_t bme280_comp_t(const Bme280Calib& c, int32_t adc_t, int32_t& t_fine) {
  int32_t v1 = (((adc_t >> 3) - ((int32_t)c.T1 << 1)) * (int32_t)c.T2) >> 11;
  int32_t d = (adc_t >> 4) - (int32_t)c.T1;
  int32_t v2 = (((d * d) >> 12) * (int32_t)c.T3) >> 14;
  t_fine = v1 + v2;
  return (t_fine * 5 + 128) >> 8;
}

uint32_t bme280_comp_p(const Bme280Calib& c, int32_t adc_p, int32_t t_fine) {
  int64_t v1 = (int64_t)t_fine - 128000;
  int64_t v2 = v1 * v1 * (int64_t)c.P6;
  v2 += (v1 * (int64_t)c.P5) << 17;
  v2 += (int64_t)c.P4 << 35;
  v1 = ((v1 * v1 * (int64_t)c.P3) >> 8) + ((v1 * (int64_t)c.P2) << 12);
  v1 = (((int64_t)1 << 47) + v1) * (int64_t)c.P1 >> 33;
  if (v1 == 0) return 0;
  int64_t p = 1048576 - adc_p;
  p = (((p << 31) - v2) * 3125) / v1;
  v1 = ((int64_t)c.P9 * (p >> 13) * (p >> 13)) >> 25;
  v2 = ((int64_t)c.P8 * p) >> 19;
  p = ((p + v1 + v2) >> 8) + ((int64_t)c.P7 << 4);
  return (uint32_t)p;
}

uint32_t bme280_comp_h(const Bme280Calib& c, int32_t adc_h, int32_t t_fine) {
  int32_t v = t_fine - 76800;
  v = (((((adc_h << 14) - ((int32_t)c.H4 << 20) - ((int32_t)c.H5 * v)) + 16384) >> 15) *
       (((((((v * (int32_t)c.H6) >> 10) * (((v * (int32_t)c.H3) >> 11) + 32768)) >> 10) + 2097152) *
             (int32_t)c.H2 + 8192) >> 14));
  v -= (((((v >> 15) * (v >> 15)) >> 7) * (int32_t)c.H1) >> 4);
  if (v < 0) v = 0;
  if (v > 419430400) v = 419430400;
  return (uint32_t)(v >> 12);
}

}  // namespace air
