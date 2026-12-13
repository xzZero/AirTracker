#include <cmath>
#include <cstring>

#include "filter.hpp"
#include "unity.h"

using namespace air;

static FilterState fresh() {
  FilterState s;
  memset(&s, 0, sizeof s);
  return s;
}

TEST_CASE("median5 spike", "[pure]") {
  Reading r[5] = {{22, 50, 1000}, {22.1f, 50, 1000}, {80, 50, 1000}, {21.9f, 50, 1000}, {22, 50, 1000}};
  Reading m = median5(r);
  TEST_ASSERT_FLOAT_WITHIN(0.001f, 22.0f, m.t);
}

TEST_CASE("median5 nan", "[pure]") {
  Reading r[5] = {{30, 1, 1}, {NAN, NAN, NAN}, {10, 3, 3}, {NAN, NAN, NAN}, {20, 2, 2}};
  Reading m = median5(r);
  TEST_ASSERT_FLOAT_WITHIN(0.001f, 20.0f, m.t);
  TEST_ASSERT_FLOAT_WITHIN(0.001f, 2.0f, m.h);
}

TEST_CASE("range rejects", "[pure]") {
  FilterState s = fresh();
  Reading out;
  bool any = filter_apply(s, {90, -1, 200}, 60, out);
  TEST_ASSERT_FALSE(any);
  TEST_ASSERT_FLOAT_IS_NAN(out.t);
  TEST_ASSERT_FLOAT_IS_NAN(out.h);
  TEST_ASSERT_FLOAT_IS_NAN(out.p);
  TEST_ASSERT_EQUAL_UINT32(3, s.glitches);
}

TEST_CASE("jump confirm", "[pure]") {
  FilterState s = fresh();
  Reading out;
  TEST_ASSERT_TRUE(filter_apply(s, {22, 50, 1000}, 60, out));
  TEST_ASSERT_TRUE(filter_apply(s, {28, 50, 1000}, 60, out));  // t held, h/p valid
  TEST_ASSERT_FLOAT_IS_NAN(out.t);
  TEST_ASSERT_FLOAT_WITHIN(0.001f, 50.0f, out.h);
  TEST_ASSERT_TRUE(filter_apply(s, {28.2f, 50, 1000}, 60, out));
  TEST_ASSERT_FLOAT_WITHIN(0.001f, 28.2f, out.t);
  TEST_ASSERT_EQUAL_UINT32(0, s.glitches);
}

TEST_CASE("jump drop", "[pure]") {
  FilterState s = fresh();
  Reading out;
  filter_apply(s, {22, 50, 1000}, 60, out);
  filter_apply(s, {28, 50, 1000}, 60, out);
  TEST_ASSERT_FLOAT_IS_NAN(out.t);
  TEST_ASSERT_TRUE(filter_apply(s, {22.1f, 50, 1000}, 60, out));
  TEST_ASSERT_FLOAT_WITHIN(0.001f, 22.1f, out.t);
  TEST_ASSERT_EQUAL_UINT32(1, s.glitches);
}

TEST_CASE("jump scaled", "[pure]") {
  FilterState s = fresh();
  Reading out;
  filter_apply(s, {22, 50, 1000}, 60, out);
  TEST_ASSERT_TRUE(filter_apply(s, {30, 50, 1000}, 600, out));  // limit 50 degC at dt 600
  TEST_ASSERT_FLOAT_WITHIN(0.001f, 30.0f, out.t);
}

// Counting rule: the first call with a new triple resets to 0; each further identical
// call adds 1, so 10 repeats after it (11 identical readings in total) are "stuck".
TEST_CASE("stuck", "[pure]") {
  FilterState s = fresh();
  filter_note_raw(s, 100, 200, 300);
  for (int i = 0; i < 9; i++) filter_note_raw(s, 100, 200, 300);
  TEST_ASSERT_FALSE(filter_stuck(s));
  filter_note_raw(s, 100, 200, 300);
  TEST_ASSERT_TRUE(filter_stuck(s));
  filter_note_raw(s, 100, 201, 300);
  TEST_ASSERT_FALSE(filter_stuck(s));
}
