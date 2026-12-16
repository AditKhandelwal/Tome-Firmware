// ZipArchive against ZIPs made by Python's zipfile (tools/zipfixtures.py).

#include <unity.h>

#include <cstring>
#include <string>
#include <vector>

#include "ZipArchive.h"
#include "fixtures.h"

using tome::ByteReader;
using tome::ZipArchive;
using Status = tome::ZipArchive::Status;

namespace {

class MemoryFile : public ByteReader {
 public:
  explicit MemoryFile(std::vector<uint8_t> bytes) : bytes_(std::move(bytes)) {}
  uint32_t size() const override { return static_cast<uint32_t>(bytes_.size()); }
  size_t read(uint32_t offset, uint8_t* out, size_t count) override {
    if (offset >= bytes_.size()) return 0;
    const size_t n = count < bytes_.size() - offset ? count : bytes_.size() - offset;
    memcpy(out, bytes_.data() + offset, n);
    return n;
  }
  std::vector<uint8_t>& bytes() { return bytes_; }

 private:
  std::vector<uint8_t> bytes_;
};

std::vector<uint8_t> book() { return std::vector<uint8_t>(kBookZip, kBookZip + kBookZipSize); }

uint8_t listMemory[16 * 1024];

// Where the central directory record for `name` starts (to break it on purpose).
size_t centralRecord(const std::vector<uint8_t>& z, const char* name) {
  const size_t len = strlen(name);
  for (size_t i = 0; i + 46 + len <= z.size(); ++i) {
    if (z[i] == 'P' && z[i + 1] == 'K' && z[i + 2] == 1 && z[i + 3] == 2 && z[i + 28] == len &&
        memcmp(&z[i + 46], name, len) == 0) {
      return i;
    }
  }
  TEST_FAIL_MESSAGE("central record not found");
  return 0;
}

std::string extractText(ZipArchive& zip, const char* name, Status* status = nullptr) {
  const int i = zip.find(name);
  TEST_ASSERT_TRUE_MESSAGE(i >= 0, name);
  std::vector<uint8_t> out(zip.entry(i).size + 1);
  const Status s = zip.extract(i, out.data(), zip.entry(i).size);
  if (status != nullptr) *status = s;
  return std::string(reinterpret_cast<char*>(out.data()), zip.entry(i).size);
}

}  // namespace

void test_lists_the_files() {
  MemoryFile file(book());
  ZipArchive zip;
  TEST_ASSERT_EQUAL(Status::Ok, zip.open(file, listMemory, sizeof(listMemory)));
  TEST_ASSERT_EQUAL(5, zip.count());
  TEST_ASSERT_EQUAL_STRING("mimetype", zip.name(0));
  TEST_ASSERT_EQUAL_STRING("OEBPS/big.txt", zip.name(4));
  TEST_ASSERT_EQUAL(1, zip.find("OEBPS/ch01.xhtml"));
  TEST_ASSERT_EQUAL(-1, zip.find("OEBPS/ch02.xhtml"));
  TEST_ASSERT_EQUAL(-1, zip.find("oebps/ch01.xhtml"));  // ZIP names are case-sensitive
  TEST_ASSERT_EQUAL(0, zip.entry(0).method);
  TEST_ASSERT_EQUAL(8, zip.entry(1).method);
}

void test_extracts_stored_and_deflated_files() {
  MemoryFile file(book());
  ZipArchive zip;
  TEST_ASSERT_EQUAL(Status::Ok, zip.open(file, listMemory, sizeof(listMemory)));
  Status s;
  TEST_ASSERT_EQUAL_STRING("application/epub+zip", extractText(zip, "mimetype", &s).c_str());
  TEST_ASSERT_EQUAL(Status::Ok, s);
  const std::string chapter = extractText(zip, "OEBPS/ch01.xhtml", &s);
  TEST_ASSERT_EQUAL(Status::Ok, s);
  TEST_ASSERT_TRUE(chapter.find("It was a dark and stormy night.") != std::string::npos);
  TEST_ASSERT_EQUAL_STRING("", extractText(zip, "empty.txt", &s).c_str());
  TEST_ASSERT_EQUAL(Status::Ok, s);
  extractText(zip, "trap.bin", &s);
  TEST_ASSERT_EQUAL(Status::Ok, s);
  // ~120 KB from ~36 KB: several input reads; the CRC check proves every byte.
  const std::string big = extractText(zip, "OEBPS/big.txt", &s);
  TEST_ASSERT_EQUAL(Status::Ok, s);
  TEST_ASSERT_EQUAL(kBigTextSize, big.size());
}

void test_sizes_after_the_data() {
  MemoryFile file(std::vector<uint8_t>(kStreamedZip, kStreamedZip + kStreamedZipSize));
  ZipArchive zip;
  TEST_ASSERT_EQUAL(Status::Ok, zip.open(file, listMemory, sizeof(listMemory)));
  TEST_ASSERT_EQUAL(1, zip.count());
  TEST_ASSERT_TRUE(zip.entry(0).flags & 8);  // data descriptor
  Status s;
  const std::string text = extractText(zip, "streamed.txt", &s);
  TEST_ASSERT_EQUAL(Status::Ok, s);
  TEST_ASSERT_EQUAL(4800, text.size());
  TEST_ASSERT_EQUAL(0, text.compare(0, 24, "written without seeking "));
}

void test_damage_is_caught() {
  // A changed byte inside the compressed chapter: bad stream or bad CRC.
  {
    MemoryFile file(book());
    ZipArchive zip;
    TEST_ASSERT_EQUAL(Status::Ok, zip.open(file, listMemory, sizeof(listMemory)));
    const int i = zip.find("OEBPS/big.txt");
    file.bytes()[zip.entry(i).headerOffset + 30 + 13 + 5000] ^= 0x55;
    std::vector<uint8_t> out(zip.entry(i).size);
    const Status s = zip.extract(i, out.data(), out.size());
    TEST_ASSERT_TRUE(s == Status::Damaged || s == Status::CrcMismatch);
  }
  // The listed CRC is wrong.
  {
    MemoryFile file(book());
    file.bytes()[centralRecord(file.bytes(), "OEBPS/ch01.xhtml") + 16] ^= 1;
    ZipArchive zip;
    TEST_ASSERT_EQUAL(Status::Ok, zip.open(file, listMemory, sizeof(listMemory)));
    Status s;
    extractText(zip, "OEBPS/ch01.xhtml", &s);
    TEST_ASSERT_EQUAL(Status::CrcMismatch, s);
  }
}

void test_locked_and_unknown_methods_are_refused() {
  MemoryFile file(book());
  file.bytes()[centralRecord(file.bytes(), "OEBPS/ch01.xhtml") + 8] |= 1;  // encrypted
  file.bytes()[centralRecord(file.bytes(), "mimetype") + 10] = 12;         // bzip2
  ZipArchive zip;
  TEST_ASSERT_EQUAL(Status::Ok, zip.open(file, listMemory, sizeof(listMemory)));
  Status s;
  extractText(zip, "OEBPS/ch01.xhtml", &s);
  TEST_ASSERT_EQUAL(Status::Encrypted, s);
  extractText(zip, "mimetype", &s);
  TEST_ASSERT_EQUAL(Status::UnsupportedMethod, s);
  extractText(zip, "empty.txt", &s);  // the others still open
  TEST_ASSERT_EQUAL(Status::Ok, s);
}

void test_not_a_zip() {
  ZipArchive zip;
  MemoryFile tiny(std::vector<uint8_t>{'P', 'K'});
  TEST_ASSERT_EQUAL(Status::NotZip, zip.open(tiny, listMemory, sizeof(listMemory)));
  std::vector<uint8_t> text(5000, 'a');
  MemoryFile plain(text);
  TEST_ASSERT_EQUAL(Status::NotZip, zip.open(plain, listMemory, sizeof(listMemory)));
  // Cut short (a half-copied file): the end record is gone.
  std::vector<uint8_t> cut = book();
  cut.resize(cut.size() - 40);
  MemoryFile shortFile(cut);
  TEST_ASSERT_EQUAL(Status::NotZip, zip.open(shortFile, listMemory, sizeof(listMemory)));
}

void test_room_checks() {
  MemoryFile file(book());
  ZipArchive zip;
  TEST_ASSERT_EQUAL(Status::NoRoom, zip.open(file, listMemory, 100));  // the names don't fit
  TEST_ASSERT_EQUAL(Status::NoRoom, zip.open(file, listMemory, 10));   // not even the entries
  TEST_ASSERT_EQUAL(Status::Ok, zip.open(file, listMemory, sizeof(listMemory)));
  uint8_t small[8];
  TEST_ASSERT_EQUAL(Status::BufferTooSmall, zip.extract(zip.find("mimetype"), small, sizeof(small)));
}

int main() {
  UNITY_BEGIN();
  RUN_TEST(test_lists_the_files);
  RUN_TEST(test_extracts_stored_and_deflated_files);
  RUN_TEST(test_sizes_after_the_data);
  RUN_TEST(test_damage_is_caught);
  RUN_TEST(test_locked_and_unknown_methods_are_refused);
  RUN_TEST(test_not_a_zip);
  RUN_TEST(test_room_checks);
  return UNITY_END();
}
