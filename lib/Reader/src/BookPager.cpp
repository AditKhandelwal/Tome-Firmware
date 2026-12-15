#include "BookPager.h"

namespace tome {

bool BookPager::open(GlyphCache& glyphs, ByteReader& book, uint32_t position) {
  glyphs_ = &glyphs;
  book_ = &book;
  failed_ = false;
  page_ = Page{};
  sectionCount_ = tome::sectionCount(book);
  if (sectionCount_ == 0) {  // an empty book: one empty page
    text_ = TextSpan{};
    count_ = 1, index_ = 0, complete_ = true;
    starts_[0] = 0;
    return true;
  }
  if (!loadSection(sectionOf(book, position))) return false;
  // Find the page holding `position`: lay out from the section's start until
  // the next page would begin after it.
  index_ = 0;
  while (discover(index_ + 1) && starts_[index_ + 1] <= position) ++index_;
  layoutCurrent();
  return true;
}

bool BookPager::loadSection(int k) {
  const uint32_t start = sectionStart(*book_, k);
  const uint32_t end = (k + 1 < sectionCount_) ? sectionStart(*book_, k + 1) : book_->size();
  uint32_t length = end > start ? end - start : 0;
  if (memory_ == nullptr || capacity_ < 1) {
    failed_ = true;
    return false;
  }
  if (length > capacity_ - 1) length = static_cast<uint32_t>(capacity_ - 1);  // can't happen with kMemoryBytes
  if (length > 0 && book_->read(start, memory_, length) != length) {
    failed_ = true;
    return false;
  }
  for (uint32_t i = 0; i < length; ++i) {
    if (memory_[i] == 0) memory_[i] = ' ';  // a 0 byte would end the text early
  }
  memory_[length] = 0;  // the layout relies on this (TextSpan)
  text_ = TextSpan{memory_, start, length};
  section_ = k;
  starts_[0] = start;
  count_ = 1;
  index_ = 0;
  complete_ = false;
  return true;
}

bool BookPager::discover(int page) {
  while (page >= count_) {
    if (complete_) return false;
    // Lay out the last known page to find where the one after it starts.
    Page p;
    layout_.layout(*glyphs_, text_, starts_[count_ - 1], p);
    if (p.next >= textEnd() || p.next <= starts_[count_ - 1] || count_ == kMaxPages) {
      complete_ = true;  // that was the section's last page
      return false;
    }
    starts_[count_++] = p.next;
  }
  return true;
}

void BookPager::layoutCurrent() {
  if (text_.bytes == nullptr) {
    page_ = Page{};
    return;
  }
  layout_.layout(*glyphs_, text_, starts_[index_], page_);
}

bool BookPager::next() {
  if (book_ == nullptr || failed_) return false;
  if (discover(index_ + 1)) {
    ++index_;
  } else if (section_ + 1 < sectionCount_) {
    if (!loadSection(section_ + 1)) return false;
  } else {
    return false;  // the end of the book
  }
  layoutCurrent();
  return true;
}

bool BookPager::previous() {
  if (book_ == nullptr || failed_) return false;
  if (index_ > 0) {
    --index_;
  } else if (section_ > 0) {
    // Back into the previous section: lay it all out to find its last page.
    if (!loadSection(section_ - 1)) return false;
    while (discover(count_)) {
    }
    index_ = count_ - 1;
  } else {
    return false;  // the start of the book
  }
  layoutCurrent();
  return true;
}

}  // namespace tome
