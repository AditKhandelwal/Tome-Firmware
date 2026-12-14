// Tests for ListLayout: row positions, tap -> item, paging.
// Run on the computer with: pio test -e native

#include <unity.h>

#include "ListLayout.h"

using tome::ListLayout;

namespace {

// Like the Files mockup: full width, rows from y 165, 72 px each, footer
// from y 736 -> 7 rows a page. A folder with 10 items: pages of 7 and 3.
ListLayout files(int count = 10) {
  ListLayout l;
  l.x = 0;
  l.y = 165;
  l.width = 480;
  l.rowHeight = 72;
  l.rowsPerPage = ListLayout::rowsThatFit(736 - 165, 72);
  l.count = count;
  return l;
}

}  // namespace

void setUp() {}
void tearDown() {}

void test_rows_that_fit_rounds_down() {
  TEST_ASSERT_EQUAL(7, ListLayout::rowsThatFit(571, 72));  // 7.9 rows -> 7
  TEST_ASSERT_EQUAL(8, ListLayout::rowsThatFit(576, 72));  // exactly 8
  TEST_ASSERT_EQUAL(0, ListLayout::rowsThatFit(50, 72));
  TEST_ASSERT_EQUAL(0, ListLayout::rowsThatFit(500, 0));   // bad row height: no crash
}

void test_page_count() {
  TEST_ASSERT_EQUAL(2, files(10).pageCount());
  TEST_ASSERT_EQUAL(1, files(7).pageCount());  // exactly one full page
  TEST_ASSERT_EQUAL(2, files(8).pageCount());  // one item spills over
  TEST_ASSERT_EQUAL(1, files(0).pageCount());  // empty folder: still "1 / 1"
}

void test_rows_on_each_page() {
  const ListLayout l = files(10);
  TEST_ASSERT_EQUAL(0, l.firstOnPage(0));
  TEST_ASSERT_EQUAL(7, l.rowsOnPage(0));
  TEST_ASSERT_EQUAL(7, l.firstOnPage(1));
  TEST_ASSERT_EQUAL(3, l.rowsOnPage(1));  // last page is partly empty
  TEST_ASSERT_EQUAL(0, files(0).rowsOnPage(0));
}

void test_clamp_page() {
  const ListLayout l = files(10);
  TEST_ASSERT_EQUAL(0, l.clampPage(-1));  // swipe back on the first page
  TEST_ASSERT_EQUAL(1, l.clampPage(2));   // swipe on past the last page
  TEST_ASSERT_EQUAL(1, l.clampPage(1));
}

void test_page_of_item() {
  const ListLayout l = files(10);
  TEST_ASSERT_EQUAL(0, l.pageOf(6));
  TEST_ASSERT_EQUAL(1, l.pageOf(7));
  TEST_ASSERT_EQUAL(1, l.pageOf(99));  // past the end: the last page
}

void test_row_top() {
  const ListLayout l = files();
  TEST_ASSERT_EQUAL(165, l.rowTop(0));
  TEST_ASSERT_EQUAL(165 + 3 * 72, l.rowTop(3));
}

void test_tap_lands_on_the_right_item() {
  const ListLayout l = files(10);
  TEST_ASSERT_EQUAL(0, l.itemAt(0, 240, 165));        // top edge of the first row
  TEST_ASSERT_EQUAL(0, l.itemAt(0, 240, 165 + 71));   // bottom pixel of the first row
  TEST_ASSERT_EQUAL(1, l.itemAt(0, 240, 165 + 72));   // the line between rows: lower row
  TEST_ASSERT_EQUAL(8, l.itemAt(1, 240, 165 + 100));  // page 2, second row = item 8
}

void test_tap_misses() {
  const ListLayout l = files(10);
  TEST_ASSERT_EQUAL(-1, l.itemAt(0, 240, 100));            // title area above the list
  TEST_ASSERT_EQUAL(-1, l.itemAt(0, 240, 165 + 7 * 72));   // footer below the 7th row
  TEST_ASSERT_EQUAL(-1, l.itemAt(1, 240, 165 + 3 * 72));   // empty part of the last page
  TEST_ASSERT_EQUAL(-1, l.itemAt(0, 480, 200));            // just right of the screen
  TEST_ASSERT_EQUAL(-1, files(0).itemAt(0, 240, 200));     // empty folder
}

void test_list_not_at_the_left_edge() {
  // A narrower list, e.g. inside a panel: taps left of it miss.
  ListLayout l = files(3);
  l.x = 24;
  l.width = 432;
  TEST_ASSERT_EQUAL(-1, l.itemAt(0, 23, 200));
  TEST_ASSERT_EQUAL(0, l.itemAt(0, 24, 200));
  TEST_ASSERT_EQUAL(0, l.itemAt(0, 455, 200));
  TEST_ASSERT_EQUAL(-1, l.itemAt(0, 456, 200));
}

int main() {
  UNITY_BEGIN();
  RUN_TEST(test_rows_that_fit_rounds_down);
  RUN_TEST(test_page_count);
  RUN_TEST(test_rows_on_each_page);
  RUN_TEST(test_clamp_page);
  RUN_TEST(test_page_of_item);
  RUN_TEST(test_row_top);
  RUN_TEST(test_tap_lands_on_the_right_item);
  RUN_TEST(test_tap_misses);
  RUN_TEST(test_list_not_at_the_left_edge);
  return UNITY_END();
}
