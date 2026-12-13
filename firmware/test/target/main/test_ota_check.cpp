#include "unity.h"
#include "ota_check.hpp"

using namespace air;

// SHA-256("abc")
static const uint8_t kAbc[32] = {0xba, 0x78, 0x16, 0xbf, 0x8f, 0x01, 0xcf, 0xea, 0x41, 0x41, 0x40,
                                 0xde, 0x5d, 0xae, 0x22, 0x23, 0xb0, 0x03, 0x61, 0xa3, 0x96, 0x17,
                                 0x7a, 0x9c, 0xb4, 0x10, 0xff, 0x61, 0xf2, 0x00, 0x15, 0xad};
static const char* kAbcHex = "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad";

TEST_CASE("ota_check_sha256 rejects mismatch", "[pure]") {
  TEST_ASSERT_TRUE(sha256_hex_equal(kAbc, kAbcHex));
  // last digit d -> e
  TEST_ASSERT_FALSE(sha256_hex_equal(kAbc, "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ae"));
  // first byte changed
  TEST_ASSERT_FALSE(sha256_hex_equal(kAbc, "aa7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad"));
  // too short / too long / null
  TEST_ASSERT_FALSE(sha256_hex_equal(kAbc, "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015a"));
  TEST_ASSERT_FALSE(sha256_hex_equal(kAbc, "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad0"));
  TEST_ASSERT_FALSE(sha256_hex_equal(kAbc, nullptr));
}

TEST_CASE("sha256 hex case-insensitive", "[pure]") {
  TEST_ASSERT_TRUE(sha256_hex_equal(kAbc, "BA7816BF8F01CFEA414140DE5DAE2223B00361A396177A9CB410FF61F20015AD"));
  TEST_ASSERT_TRUE(sha256_hex_equal(kAbc, "Ba7816bF8f01cfEA414140de5dae2223b00361a396177a9cb410ff61f20015aD"));
}

TEST_CASE("ota_url_ok", "[pure]") {
  // http no sha false
  TEST_ASSERT_FALSE(ota_url_ok("http://192.168.1.10:8000/airtracker.bin", nullptr));
  TEST_ASSERT_FALSE(ota_url_ok("http://192.168.1.10:8000/airtracker.bin", ""));
  // http sha true
  TEST_ASSERT_TRUE(ota_url_ok("http://192.168.1.10:8000/airtracker.bin", kAbcHex));
  // https no sha true
  TEST_ASSERT_TRUE(ota_url_ok("https://example.com/fw.bin", nullptr));
  TEST_ASSERT_TRUE(ota_url_ok("https://example.com/fw.bin", ""));
  TEST_ASSERT_TRUE(ota_url_ok("https://example.com/fw.bin", kAbcHex));
  // bad hex false
  TEST_ASSERT_FALSE(ota_url_ok("https://example.com/fw.bin", "zz7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad"));
  TEST_ASSERT_FALSE(ota_url_ok("http://192.168.1.10/fw.bin", "ba7816"));
  // other schemes / empty host
  TEST_ASSERT_FALSE(ota_url_ok("ftp://example.com/fw.bin", kAbcHex));
  TEST_ASSERT_FALSE(ota_url_ok("https://", nullptr));
  TEST_ASSERT_FALSE(ota_url_ok(nullptr, kAbcHex));
}
