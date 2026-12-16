// Tests for the Library's stored data: book ids, per-book state (with its
// checksum), the recent-books list and the order the Library shows books in.

#include <unity.h>

#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

#include "BookState.h"
#include "Bookmarks.h"
#include "TitleFromName.h"
#include "Crc32.h"
#include "RecentBooks.h"

using namespace tome;

void test_crc32_matches_the_standard_check_value() {
  // The standard check: CRC-32 of "123456789" is 0xCBF43926.
  TEST_ASSERT_EQUAL_HEX32(0xCBF43926, crc32(reinterpret_cast<const uint8_t*>("123456789"), 9));
}

void test_book_id_changes_with_name_size_and_time() {
  char a[kBookIdChars], b[kBookIdChars], c[kBookIdChars], d[kBookIdChars];
  bookId("Book.txt", 1000, 42, a);
  bookId("Book.txt", 1000, 42, b);
  TEST_ASSERT_EQUAL_STRING(a, b);  // same file, same id
  TEST_ASSERT_EQUAL(8, strlen(a));
  bookId("Book2.txt", 1000, 42, b);
  bookId("Book.txt", 1001, 42, c);
  bookId("Book.txt", 1000, 43, d);  // replaced by a same-size edit
  TEST_ASSERT_NOT_EQUAL(0, strcmp(a, b));
  TEST_ASSERT_NOT_EQUAL(0, strcmp(a, c));
  TEST_ASSERT_NOT_EQUAL(0, strcmp(a, d));
}

void test_book_state_round_trip() {
  BookState s;
  s.position = 123456;
  s.bookSize = 788987;
  s.firstOpened = 1765843200;
  s.lastOpened = 1765929600;
  strcpy(s.title, "Shadow Slave \xE5\xBD\xB1");  // with a kanji
  uint8_t bytes[kBookStateMaxBytes];
  const size_t n = encodeBookState(s, bytes);
  BookState back;
  TEST_ASSERT_TRUE(decodeBookState(bytes, n, back));
  TEST_ASSERT_EQUAL(s.position, back.position);
  TEST_ASSERT_EQUAL(s.bookSize, back.bookSize);
  TEST_ASSERT_EQUAL(s.firstOpened, back.firstOpened);
  TEST_ASSERT_EQUAL(s.lastOpened, back.lastOpened);
  TEST_ASSERT_EQUAL_STRING(s.title, back.title);
  TEST_ASSERT_EQUAL(15, back.percent());
}

void test_damaged_book_state_is_rejected() {
  BookState s;
  s.position = 5;
  s.bookSize = 10;
  strcpy(s.title, "Title");
  uint8_t bytes[kBookStateMaxBytes];
  const size_t n = encodeBookState(s, bytes);
  BookState out;
  out.position = 99;

  uint8_t flipped[kBookStateMaxBytes];
  memcpy(flipped, bytes, n);
  flipped[6] ^= 0x01;  // one bit of the position
  TEST_ASSERT_FALSE(decodeBookState(flipped, n, out));
  TEST_ASSERT_FALSE(decodeBookState(bytes, n - 1, out));  // cut short (power cut)
  TEST_ASSERT_FALSE(decodeBookState(bytes, 3, out));
  memcpy(flipped, bytes, n);
  flipped[0] = 'X';  // not a state file
  TEST_ASSERT_FALSE(decodeBookState(flipped, n, out));
  TEST_ASSERT_EQUAL(99, out.position);  // left untouched
}

void test_long_title_cut_on_a_character_boundary() {
  BookState s;
  std::string title;
  for (int i = 0; i < 60; ++i) title += "\xE7\x8C\xAB";  // 180 bytes of kanji
  copyTitle(title.c_str(), s.title, sizeof(s.title));
  TEST_ASSERT_EQUAL(120, strlen(s.title));  // 40 whole kanji
  uint8_t bytes[kBookStateMaxBytes];
  BookState back;
  TEST_ASSERT_TRUE(decodeBookState(bytes, encodeBookState(s, bytes), back));
  TEST_ASSERT_EQUAL_STRING(s.title, back.title);
}

void test_stored_percent_wins_and_round_trips() {
  BookState s;
  s.position = 10;  // place in one chapter: says nothing about the book
  s.bookSize = 1000;
  TEST_ASSERT_EQUAL(1, s.percent());
  s.storedPercent = 42;
  TEST_ASSERT_EQUAL(42, s.percent());
  uint8_t bytes[kBookStateMaxBytes];
  BookState back;
  TEST_ASSERT_TRUE(decodeBookState(bytes, encodeBookState(s, bytes), back));
  TEST_ASSERT_EQUAL(42, back.storedPercent);
  TEST_ASSERT_EQUAL(42, back.percent());
}

void test_bookmarks_order_pages_and_file() {
  static Bookmarks marks;  // static: ~13 KB
  marks.clear();
  Bookmark a;
  a.chapter = 2;
  a.position = 500;
  strcpy(a.chapterName, "Chapter 3");
  strcpy(a.snippet, "It was a dark night");
  Bookmark b = a;
  b.chapter = 1;
  b.position = 9000;
  Bookmark c = a;
  c.position = 100;
  TEST_ASSERT_TRUE(marks.add(a));
  TEST_ASSERT_TRUE(marks.add(b));
  TEST_ASSERT_TRUE(marks.add(c));
  TEST_ASSERT_FALSE(marks.add(a));  // already marked
  TEST_ASSERT_EQUAL(3, marks.count());
  TEST_ASSERT_EQUAL(1, marks.at(0).chapter);  // in reading order
  TEST_ASSERT_EQUAL(100, marks.at(1).position);
  // A page holding bytes [0, 600) of chapter 2: both of its marks are on it.
  TEST_ASSERT_TRUE(marks.anyIn(2, 0, 600));
  TEST_ASSERT_FALSE(marks.anyIn(2, 600, 900));
  TEST_ASSERT_FALSE(marks.anyIn(1, 0, 600));  // same bytes, other chapter

  static uint8_t bytes[kBookmarksMaxBytes];
  const size_t n = encodeBookmarks(marks, bytes);
  static Bookmarks back;
  TEST_ASSERT_TRUE(decodeBookmarks(bytes, n, back));
  TEST_ASSERT_EQUAL(3, back.count());
  TEST_ASSERT_EQUAL_STRING("It was a dark night", back.at(2).snippet);
  bytes[10] ^= 1;  // damaged: nothing, not something wrong
  TEST_ASSERT_FALSE(decodeBookmarks(bytes, n, back));
  TEST_ASSERT_FALSE(decodeBookmarks(bytes, n - 1, back));

  TEST_ASSERT_EQUAL(2, marks.removeIn(2, 0, 600));
  TEST_ASSERT_EQUAL(1, marks.count());
  marks.removeAt(0);
  TEST_ASSERT_EQUAL(0, marks.count());
}

void test_percent() {
  BookState s;
  TEST_ASSERT_EQUAL(0, s.percent());  // empty
  s.bookSize = 200;
  s.position = 199;
  TEST_ASSERT_EQUAL(99, s.percent());
  s.position = 200;
  TEST_ASSERT_EQUAL(100, s.percent());
}

void test_recent_books_newest_first_and_capped() {
  RecentBooks r;
  r.touch("a.txt");
  r.touch("b.txt");
  r.touch("c.txt");
  TEST_ASSERT_EQUAL(3, r.count());
  TEST_ASSERT_EQUAL_STRING("c.txt", r.at(0));
  r.touch("a.txt");  // moves up, not listed twice
  TEST_ASSERT_EQUAL(3, r.count());
  TEST_ASSERT_EQUAL_STRING("a.txt", r.at(0));
  TEST_ASSERT_EQUAL_STRING("c.txt", r.at(1));
  TEST_ASSERT_EQUAL_STRING("b.txt", r.at(2));

  char name[16];
  for (int i = 0; i < 30; ++i) {
    snprintf(name, sizeof(name), "book%02d.txt", i);
    r.touch(name);
  }
  TEST_ASSERT_EQUAL(RecentBooks::kMax, r.count());
  TEST_ASSERT_EQUAL_STRING("book29.txt", r.at(0));
  TEST_ASSERT_EQUAL_STRING("book10.txt", r.at(RecentBooks::kMax - 1));
}

void test_recent_books_round_trip_and_damage() {
  RecentBooks r;
  r.touch("one.txt");
  r.touch("\xE5\xBD\xB1.txt");
  std::vector<uint8_t> bytes(RecentBooks::kMaxBytes);
  const size_t n = r.encode(bytes.data());
  RecentBooks back;
  TEST_ASSERT_TRUE(back.decode(bytes.data(), n));
  TEST_ASSERT_EQUAL(2, back.count());
  TEST_ASSERT_EQUAL_STRING("\xE5\xBD\xB1.txt", back.at(0));
  bytes[7] ^= 0x20;
  TEST_ASSERT_FALSE(back.decode(bytes.data(), n));
  TEST_ASSERT_EQUAL(0, back.count());  // damaged: start empty
}

void test_library_order_recent_first_then_a_to_z() {
  std::vector<DirEntry> room(10);
  DirListing books(room.data(), 10);
  books.add("Alpha.txt", false, 1);
  books.add("Beta.txt", false, 1);
  books.add("Gamma.txt", false, 1);
  books.add("Delta.txt", false, 1);
  books.sort();  // Alpha, Beta, Delta, Gamma
  RecentBooks recent;
  recent.touch("Gone.txt");  // deleted since: skipped
  recent.touch("Gamma.txt");
  recent.touch("Beta.txt");  // newest
  int order[4];
  libraryOrder(books, recent, order);
  TEST_ASSERT_EQUAL_STRING("Beta.txt", books.at(order[0]).name);
  TEST_ASSERT_EQUAL_STRING("Gamma.txt", books.at(order[1]).name);
  TEST_ASSERT_EQUAL_STRING("Alpha.txt", books.at(order[2]).name);
  TEST_ASSERT_EQUAL_STRING("Delta.txt", books.at(order[3]).name);
}

void setUp() {}
void tearDown() {}


void test_book_state_chapter_and_old_files() {
  BookState s;
  s.position = 1234;
  s.chapter = 300;  // more than one byte
  s.textFormat = 1;
  strcpy(s.title, "Shadow Slave Vol1");
  uint8_t bytes[kBookStateMaxBytes];
  const size_t n = encodeBookState(s, bytes);
  BookState back;
  TEST_ASSERT_TRUE(decodeBookState(bytes, n, back));
  TEST_ASSERT_EQUAL(300, back.chapter);
  TEST_ASSERT_EQUAL(1, back.textFormat);
  TEST_ASSERT_EQUAL(1234, back.position);
  TEST_ASSERT_EQUAL_STRING("Shadow Slave Vol1", back.title);

  // A "TBK1" file saved before EPUBs (no chapter, no format) still reads.
  uint8_t v1[64];
  size_t m = 0;
  memcpy(v1, "TBK1", 4);
  m = 4;
  const uint32_t fields[4] = {777, 1000, 5, 6};
  for (uint32_t f : fields)
    for (int i = 0; i < 4; ++i) v1[m++] = static_cast<uint8_t>(f >> (8 * i));
  v1[m++] = 2;
  v1[m++] = 'H';
  v1[m++] = 'P';
  const uint32_t crc = tome::crc32(v1, m);
  for (int i = 0; i < 4; ++i) v1[m++] = static_cast<uint8_t>(crc >> (8 * i));
  TEST_ASSERT_TRUE(decodeBookState(v1, m, back));
  TEST_ASSERT_EQUAL(777, back.position);
  TEST_ASSERT_EQUAL(0, back.chapter);
  TEST_ASSERT_EQUAL(0, back.textFormat);
  TEST_ASSERT_EQUAL_STRING("HP", back.title);
}

void test_title_from_file_name() {
  char t[96];
  strcpy(t, "Shadow Slave");
  TEST_ASSERT_TRUE(preferFileName(t, sizeof(t), "Shadow Slave Vol3 - Guiltythree.epub", "Guiltythree"));
  TEST_ASSERT_EQUAL_STRING("Shadow Slave Vol3", t);
  // Not the author after the dash: kept.
  strcpy(t, "Shadow Slave");
  TEST_ASSERT_TRUE(preferFileName(t, sizeof(t), "Shadow Slave Vol3 - Part 2.epub", "Guiltythree"));
  TEST_ASSERT_EQUAL_STRING("Shadow Slave Vol3 - Part 2", t);
  // The file name doesn't start with the title: unchanged.
  strcpy(t, "Harry Potter and the Sorcerer's Stone");
  TEST_ASSERT_FALSE(preferFileName(t, sizeof(t), "Rowling J.K.  - 1. Harry Potter and the Sorcerers Stone.epub",
                                   "J.K. Rowling"));
  TEST_ASSERT_EQUAL_STRING("Harry Potter and the Sorcerer's Stone", t);
  // Same as the title (any case), or only the author added: unchanged.
  strcpy(t, "Pride and Prejudice");
  TEST_ASSERT_FALSE(preferFileName(t, sizeof(t), "pride and prejudice.epub", "Jane Austen"));
  TEST_ASSERT_FALSE(preferFileName(t, sizeof(t), "Pride and Prejudice - Jane Austen.epub", "Jane Austen, A. N. Editor"));
  TEST_ASSERT_EQUAL_STRING("Pride and Prejudice", t);
  // Not at a word break.
  strcpy(t, "Shadow");
  TEST_ASSERT_FALSE(preferFileName(t, sizeof(t), "Shadows of Ice.epub", ""));
  // No title: nothing to compare with.
  t[0] = '\0';
  TEST_ASSERT_FALSE(preferFileName(t, sizeof(t), "Anything.epub", ""));
}

int main() {
  UNITY_BEGIN();
  RUN_TEST(test_crc32_matches_the_standard_check_value);
  RUN_TEST(test_book_id_changes_with_name_size_and_time);
  RUN_TEST(test_book_state_round_trip);
  RUN_TEST(test_damaged_book_state_is_rejected);
  RUN_TEST(test_long_title_cut_on_a_character_boundary);
  RUN_TEST(test_percent);
  RUN_TEST(test_bookmarks_order_pages_and_file);
  RUN_TEST(test_stored_percent_wins_and_round_trips);
  RUN_TEST(test_book_state_chapter_and_old_files);
  RUN_TEST(test_recent_books_newest_first_and_capped);
  RUN_TEST(test_recent_books_round_trip_and_damage);
  RUN_TEST(test_library_order_recent_first_then_a_to_z);
  RUN_TEST(test_title_from_file_name);
  return UNITY_END();
}
