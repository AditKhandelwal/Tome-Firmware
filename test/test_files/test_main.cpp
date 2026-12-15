// Tests for FileNames: extensions, hidden names, sizes, name hashes, paths.
// Run on the computer with: pio test -e native

#include <unity.h>

#include <cstring>

#include "DirListing.h"
#include "FileNames.h"

void setUp() {}
void tearDown() {}

void test_extension_ignores_case() {
  TEST_ASSERT_TRUE(tome::hasExtension("book.epub", ".epub"));
  TEST_ASSERT_TRUE(tome::hasExtension("BOOK.EPUB", ".epub"));
  TEST_ASSERT_FALSE(tome::hasExtension("book.epub.txt", ".epub"));
  TEST_ASSERT_FALSE(tome::hasExtension("pub", ".epub"));  // shorter than the extension
}

void test_extension_with_utf8_name() {
  // "本.epub" in UTF-8: bytes above 127 must not upset the comparison.
  TEST_ASSERT_TRUE(tome::hasExtension("\xE6\x9C\xAC.epub", ".epub"));
}

void test_hidden_names() {
  TEST_ASSERT_TRUE(tome::isHiddenName(".Trashes"));
  TEST_ASSERT_TRUE(tome::isHiddenName("._book.epub"));  // macOS leaves these on cards
  TEST_ASSERT_TRUE(tome::isHiddenName("System Volume Information"));
  TEST_ASSERT_FALSE(tome::isHiddenName("Books"));
}

void test_format_size() {
  char s[16];
  tome::formatSize(0, s, sizeof(s));
  TEST_ASSERT_EQUAL_STRING("0 B", s);
  tome::formatSize(1023, s, sizeof(s));
  TEST_ASSERT_EQUAL_STRING("1023 B", s);
  tome::formatSize(1536, s, sizeof(s));
  TEST_ASSERT_EQUAL_STRING("1.5 KB", s);
  tome::formatSize(1024ull * 1024, s, sizeof(s));
  TEST_ASSERT_EQUAL_STRING("1.0 MB", s);
  tome::formatSize(8ull * 1000 * 1000 * 1000, s, sizeof(s));  // an "8 GB" card
  TEST_ASSERT_EQUAL_STRING("7.4 GB", s);
}

void test_format_size_never_overflows_buffer() {
  char s[4];
  tome::formatSize(1536, s, sizeof(s));
  TEST_ASSERT_EQUAL(3, strlen(s));  // cut short, but still ends with '\0'
}

void test_name_hash() {
  TEST_ASSERT_EQUAL_UINT32(tome::nameHash("book.epub"), tome::nameHash("book.epub"));
  TEST_ASSERT_NOT_EQUAL(tome::nameHash("book1.epub"), tome::nameHash("book2.epub"));
  TEST_ASSERT_EQUAL_UINT32(2166136261u, tome::nameHash(""));  // FNV-1a of nothing
}

void test_append_path() {
  char path[32] = "/";
  size_t len = 1;
  TEST_ASSERT_TRUE(tome::appendPath(path, sizeof(path), len, "Books"));
  TEST_ASSERT_EQUAL_STRING("/Books", path);
  TEST_ASSERT_TRUE(tome::appendPath(path, sizeof(path), len, "a.epub"));
  TEST_ASSERT_EQUAL_STRING("/Books/a.epub", path);
  TEST_ASSERT_EQUAL(strlen(path), len);
}

void test_append_path_too_long() {
  char path[10] = "/abc";
  size_t len = 4;
  TEST_ASSERT_FALSE(tome::appendPath(path, sizeof(path), len, "toolong"));  // needs 13
  TEST_ASSERT_EQUAL_STRING("/abc", path);
  TEST_ASSERT_EQUAL(4, len);
  TEST_ASSERT_TRUE(tome::appendPath(path, sizeof(path), len, "defg"));  // exactly 10 with '\0'
  TEST_ASSERT_EQUAL_STRING("/abc/defg", path);
}

void test_parent_path() {
  char path[64] = "/Books/Novels";
  size_t len = strlen(path);
  TEST_ASSERT_TRUE(tome::parentPath(path, len));
  TEST_ASSERT_EQUAL_STRING("/Books", path);
  TEST_ASSERT_EQUAL(6, len);
  TEST_ASSERT_TRUE(tome::parentPath(path, len));
  TEST_ASSERT_EQUAL_STRING("/", path);
  TEST_ASSERT_EQUAL(1, len);
  TEST_ASSERT_FALSE(tome::parentPath(path, len));  // already the root
  TEST_ASSERT_EQUAL_STRING("/", path);
}

tome::DirEntry storage[4];

void test_listing_sorts_folders_first_then_a_to_z() {
  tome::DirListing list(storage, 4);
  list.add("notes.txt", false, 4096);
  list.add("Japanese", true, 0);
  list.add("apple.epub", false, 100);
  list.add("Books", true, 0);
  list.sort();
  TEST_ASSERT_EQUAL_STRING("Books", list.at(0).name);
  TEST_ASSERT_EQUAL_STRING("Japanese", list.at(1).name);
  TEST_ASSERT_EQUAL_STRING("apple.epub", list.at(2).name);  // case ignored: a < n
  TEST_ASSERT_EQUAL_STRING("notes.txt", list.at(3).name);
  TEST_ASSERT_EQUAL(4096u, list.at(3).size);
}

void test_listing_full_counts_skipped() {
  tome::DirListing list(storage, 4);
  for (int i = 0; i < 6; ++i) list.add("x", false, 1);
  TEST_ASSERT_EQUAL(4, list.count());
  TEST_ASSERT_EQUAL(2, list.skipped());
  list.clear();
  TEST_ASSERT_EQUAL(0, list.count());
  TEST_ASSERT_EQUAL(0, list.skipped());
}

void test_listing_cuts_long_names() {
  tome::DirListing list(storage, 4);
  char longName[300];
  memset(longName, 'a', sizeof(longName) - 1);
  longName[sizeof(longName) - 1] = '\0';
  list.add(longName, false, 1);
  TEST_ASSERT_EQUAL(tome::DirEntry::kNameMax - 1, strlen(list.at(0).name));
}

void test_listing_keep_only() {
  tome::DirEntry storage[8];
  tome::DirListing l(storage, 8);
  l.add("b.bmp", false, 1);
  l.add("Folder", true, 0);
  l.add("a.txt", false, 1);
  l.add("c.BMP", false, 1);
  l.keepOnly([](const tome::DirEntry& e) { return !e.isDir && tome::hasExtension(e.name, ".bmp"); });
  TEST_ASSERT_EQUAL(2, l.count());
  TEST_ASSERT_EQUAL_STRING("b.bmp", l.at(0).name);  // order kept
  TEST_ASSERT_EQUAL_STRING("c.BMP", l.at(1).name);
}

int main() {
  UNITY_BEGIN();
  RUN_TEST(test_extension_ignores_case);
  RUN_TEST(test_extension_with_utf8_name);
  RUN_TEST(test_hidden_names);
  RUN_TEST(test_format_size);
  RUN_TEST(test_format_size_never_overflows_buffer);
  RUN_TEST(test_name_hash);
  RUN_TEST(test_append_path);
  RUN_TEST(test_append_path_too_long);
  RUN_TEST(test_parent_path);
  RUN_TEST(test_listing_sorts_folders_first_then_a_to_z);
  RUN_TEST(test_listing_full_counts_skipped);
  RUN_TEST(test_listing_cuts_long_names);
  RUN_TEST(test_listing_keep_only);
  return UNITY_END();
}
