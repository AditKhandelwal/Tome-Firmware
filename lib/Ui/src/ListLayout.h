// ListLayout: the arithmetic behind every tappable list (Files, Library,
// Settings, pickers, Kioku decks).
//
// It answers three questions and nothing else:
//   - where does each row go on screen?
//   - which row did a tap land on?
//   - which rows belong on which page?
// Drawing the rows, and what a row means, stay in each screen. Like Slider,
// it holds no state: the screen keeps its own current page number.
//
// A list whose rows don't all fit is split into pages (e-ink can't scroll
// smoothly; a page flip is one fast refresh).
//
// Plain C++ only: builds and tests on the computer.

#pragma once

namespace tome {

struct ListLayout {
  int x = 0;            // list area: left edge, logical pixels
  int y = 0;            // top of the first row
  int width = 0;
  int rowHeight = 0;    // every row is the same height
  int rowsPerPage = 0;  // how many rows fit on one page
  int count = 0;        // how many items the whole list has

  // How many rows of rowHeight fit in areaHeight pixels (0 if none do).
  static int rowsThatFit(int areaHeight, int rowHeight);

  // Pages in the list. An empty list still has 1 (empty) page, so the screen
  // can always say "1 / 1".
  int pageCount() const;

  // `page` moved into 0..pageCount()-1. Use it for next/previous page and
  // after the list shrinks (e.g. a file was deleted).
  int clampPage(int page) const;

  // Index of the first item on `page`, and how many items that page shows
  // (the last page may be partly empty).
  int firstOnPage(int page) const;
  int rowsOnPage(int page) const;

  // The page that shows item `index` (to reopen a folder at the last item).
  int pageOf(int index) const;

  // Top edge on screen of the row in `slot` (0 = first row of any page).
  int rowTop(int slot) const;

  // The item index under a tap at (px, py) on `page`, or -1 if the tap
  // missed every row (outside the list, or below the last row). A tap exactly
  // on the line between two rows belongs to the lower row.
  int itemAt(int page, int px, int py) const;
};

}  // namespace tome
