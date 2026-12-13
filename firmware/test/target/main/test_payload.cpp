#include <cstring>
#include "unity.h"
#include "payload.hpp"

using namespace air;

static PayloadMeta meta(const char* name = "Living") {
  return PayloadMeta{"tok", "id1", name, "1.0", nullptr, -60, 60, 300, 2, 7, true};
}

TEST_CASE("payload escapes quotes and backslashes", "[pure]") {
  SampleBuf<8> b{};
  char buf[512];
  int n = payload_build(buf, sizeof buf, meta("Li\"v\\ing"), b, 0, 100);
  TEST_ASSERT_TRUE(n > 0);
  TEST_ASSERT_NOT_NULL(strstr(buf, "\"name\":\"Li\\\"v\\\\ing\""));
}

TEST_CASE("payload nulls and age", "[pure]") {
  SampleBuf<8> b{};
  b.push(Sample{100, 5, T_NONE, 4820, 101234});
  char buf[512];
  int n = payload_build(buf, sizeof buf, meta(), b, 1, 160);
  TEST_ASSERT_TRUE(n > 0);
  TEST_ASSERT_NOT_NULL(strstr(buf, "\"t\":null"));
  TEST_ASSERT_NOT_NULL(strstr(buf, "\"age\":60"));
  TEST_ASSERT_NOT_NULL(strstr(buf, "\"h\":48.20"));
  TEST_ASSERT_NOT_NULL(strstr(buf, "\"p\":1012.34"));
  TEST_ASSERT_NOT_NULL(strstr(buf, "\"ota\":null"));
  b.items[0].t_c = -5;
  payload_build(buf, sizeof buf, meta(), b, 1, 160);
  TEST_ASSERT_NOT_NULL(strstr(buf, "\"t\":-0.05"));
}

TEST_CASE("payload too small", "[pure]") {
  SampleBuf<8> b{};
  char buf[512];
  TEST_ASSERT_EQUAL_INT(-1, payload_build(buf, 10, meta(), b, 0, 0));
}

TEST_CASE("payload heartbeat", "[pure]") {
  SampleBuf<8> b{};
  char buf[512];
  int n = payload_build(buf, sizeof buf, meta(), b, 0, 0);
  const char* want =
      "{\"token\":\"tok\",\"id\":\"id1\",\"name\":\"Living\",\"fw\":\"1.0\",\"rssi\":-60,"
      "\"sample_interval\":60,\"upload_interval\":300,\"sensor\":true,\"glitches\":2,"
      "\"boot\":7,\"ota\":null,\"samples\":[]}";
  TEST_ASSERT_EQUAL_INT((int)strlen(want), n);
  TEST_ASSERT_EQUAL_STRING(want, buf);
}
