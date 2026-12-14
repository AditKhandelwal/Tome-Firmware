#include "ListLayout.h"

namespace tome {

int ListLayout::rowsThatFit(int areaHeight, int rowHeight) {
  if (areaHeight <= 0 || rowHeight <= 0) return 0;
  return areaHeight / rowHeight;  // integer division rounds down: partial rows don't count
}

int ListLayout::pageCount() const {
  if (count <= 0 || rowsPerPage <= 0) return 1;
  return (count + rowsPerPage - 1) / rowsPerPage;  // round up: 10 items, 9 a page -> 2
}

int ListLayout::clampPage(int page) const {
  if (page < 0) return 0;
  const int last = pageCount() - 1;
  return page > last ? last : page;
}

int ListLayout::firstOnPage(int page) const {
  if (rowsPerPage <= 0) return 0;
  return clampPage(page) * rowsPerPage;
}

int ListLayout::rowsOnPage(int page) const {
  if (count <= 0 || rowsPerPage <= 0) return 0;
  const int left = count - firstOnPage(page);
  return left < rowsPerPage ? left : rowsPerPage;
}

int ListLayout::pageOf(int index) const {
  if (index < 0 || rowsPerPage <= 0) return 0;
  return clampPage(index / rowsPerPage);
}

int ListLayout::rowTop(int slot) const { return y + slot * rowHeight; }

int ListLayout::itemAt(int page, int px, int py) const {
  if (rowHeight <= 0) return -1;
  if (px < x || px >= x + width) return -1;  // left or right of the list
  if (py < y) return -1;                     // above the first row

  const int slot = (py - y) / rowHeight;  // which row band the tap is in
  if (slot >= rowsOnPage(page)) return -1;  // below the last row on this page
  return firstOnPage(page) + slot;
}

}  // namespace tome
