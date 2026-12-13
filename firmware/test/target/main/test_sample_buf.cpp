#include "unity.h"
#include "sample_buf.hpp"

using namespace air;

static Sample mk(uint32_t seq) { return Sample{seq * 10, seq, 0, 0, 0}; }

TEST_CASE("buf push drop", "[pure]") {
  SampleBuf<8> b{};
  b.push(mk(1)); b.push(mk(2)); b.push(mk(3));
  b.drop_front(2);
  TEST_ASSERT_EQUAL_UINT16(1, b.count);
  TEST_ASSERT_EQUAL_UINT32(3, b.at(0).seq);
}

TEST_CASE("buf thinning", "[pure]") {
  SampleBuf<8> b{};
  for (uint32_t i = 1; i <= 9; i++) b.push(mk(i));
  const uint32_t want[] = {1, 3, 5, 6, 7, 8, 9};
  TEST_ASSERT_EQUAL_UINT16(7, b.count);
  for (uint16_t i = 0; i < 7; i++) TEST_ASSERT_EQUAL_UINT32(want[i], b.at(i).seq);
}
