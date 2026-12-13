#include <cmath>
#include <cstring>

#include "bme280_comp.hpp"
#include "unity.h"

using namespace air;

static Bme280Calib datasheet_calib() {
  Bme280Calib c;
  memset(&c, 0, sizeof c);
  c.T1 = 27504; c.T2 = 26435; c.T3 = -1000;
  c.P1 = 36477; c.P2 = -10685; c.P3 = 3024; c.P4 = 2855; c.P5 = 140;
  c.P6 = -7; c.P7 = 15500; c.P8 = -14600; c.P9 = 6000;
  return c;
}

TEST_CASE("comp_t datasheet", "[pure]") {
  Bme280Calib c = datasheet_calib();
  int32_t tf = 0;
  TEST_ASSERT_EQUAL_INT32(2508, bme280_comp_t(c, 519888, tf));
}

TEST_CASE("comp_p datasheet", "[pure]") {
  Bme280Calib c = datasheet_calib();
  int32_t tf = 0;
  bme280_comp_t(c, 519888, tf);
  uint32_t p = bme280_comp_p(c, 415148, tf);
  TEST_ASSERT_FLOAT_WITHIN(1.0f, 100653.27f, (float)p / 256.0f);
  c.P1 = 0;
  TEST_ASSERT_EQUAL_UINT32(0, bme280_comp_p(c, 415148, tf));
}

TEST_CASE("comp_h float reference", "[pure]") {
  Bme280Calib c;
  memset(&c, 0, sizeof c);
  c.H1 = 75; c.H2 = 362; c.H3 = 0; c.H4 = 324; c.H5 = 50; c.H6 = 30;
  const int32_t tf = 120000;
  const int32_t adcs[3] = {20000, 30000, 40000};
  for (int i = 0; i < 3; i++) {
    double v = tf - 76800.0;
    v = (adcs[i] - (c.H4 * 64.0 + c.H5 / 16384.0 * v)) *
        (c.H2 / 65536.0 * (1.0 + c.H6 / 67108864.0 * v * (1.0 + c.H3 / 67108864.0 * v)));
    v = v * (1.0 - c.H1 * v / 524288.0);
    if (v < 0) v = 0;
    if (v > 100) v = 100;
    uint32_t h = bme280_comp_h(c, adcs[i], tf);
    TEST_ASSERT_TRUE(h <= 100u * 1024u);
    TEST_ASSERT_FLOAT_WITHIN(0.1f, (float)v, (float)h / 1024.0f);
  }
}

TEST_CASE("parse_calib nibbles", "[pure]") {
  uint8_t c1[26] = {0};
  uint8_t c2[7] = {0};
  c1[0] = 0x70; c1[1] = 0x6B;    // T1 = 27504
  c1[2] = 0xFE; c1[3] = 0xFF;    // T2 = -2
  c1[6] = 0x7D; c1[7] = 0x8E;    // P1 = 36477
  c1[25] = 75;                   // H1
  c2[0] = 0x6A; c2[1] = 0x01;    // H2 = 362
  c2[3] = 0x14; c2[4] = 0xA3; c2[5] = 0xF0;  // H4 = 0x14<<4|3 = 323, H5 = -16*16+10 = -246
  c2[6] = 0xE2;                  // H6 = -30
  Bme280Calib c = bme280_parse_calib(c1, c2);
  TEST_ASSERT_EQUAL_UINT16(27504, c.T1);
  TEST_ASSERT_EQUAL_INT16(-2, c.T2);
  TEST_ASSERT_EQUAL_UINT16(36477, c.P1);
  TEST_ASSERT_EQUAL_UINT8(75, c.H1);
  TEST_ASSERT_EQUAL_INT16(362, c.H2);
  TEST_ASSERT_EQUAL_INT16(323, c.H4);
  TEST_ASSERT_EQUAL_INT16(-246, c.H5);
  TEST_ASSERT_EQUAL_INT8(-30, c.H6);
}
