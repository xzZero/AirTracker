#include "unity.h"
#include "sched.hpp"

using namespace air;

TEST_CASE("sched backoff", "[pure]") {
  SchedState s{0, 0};
  TEST_ASSERT_TRUE(upload_due(s, 5));
  on_upload_result(s, 1000, false, 300);
  TEST_ASSERT_EQUAL_UINT32(1300, s.next_upload_ts);
  on_upload_result(s, 1000, false, 300);
  TEST_ASSERT_EQUAL_UINT32(1600, s.next_upload_ts);
  on_upload_result(s, 1000, false, 300);
  TEST_ASSERT_EQUAL_UINT32(2200, s.next_upload_ts);
  for (int i = 0; i < 3; i++) on_upload_result(s, 1000, false, 300);  // fail 6
  TEST_ASSERT_EQUAL_UINT32(4600, s.next_upload_ts);
  TEST_ASSERT_FALSE(upload_due(s, 4599));
  TEST_ASSERT_TRUE(upload_due(s, 4600));
  on_upload_result(s, 1000, true, 300);
  TEST_ASSERT_EQUAL_UINT32(1300, s.next_upload_ts);
  TEST_ASSERT_EQUAL_UINT8(0, s.fail_count);
}

TEST_CASE("sched sleep min", "[pure]") {
  TEST_ASSERT_EQUAL_UINT32(1000, sleep_ms(70000, 60));
  TEST_ASSERT_EQUAL_UINT32(50000, sleep_ms(10000, 60));
}
