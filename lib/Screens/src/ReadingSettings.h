// ReadingSettings: how the reading page behaves (the reading menu's
// Settings panel). One set for every book, saved in NVS like TextSettings.
//
// Each value is a position in a fixed list, so a stored value can't be odd.
//
// Plain C++ only.

#pragma once

#include <cstdint>

namespace tome {

struct ReadingSettings {
  // The line under the page: nothing (the text gets the room), the book %,
  // or the time and the book %. Off by default: the menu shows both.
  enum Footer : uint8_t { kFooterOff = 0, kFooterPercent = 1, kFooterTimePercent = 2 };
  static constexpr int kFooterChoices = 3;
  uint8_t footerChoice = kFooterOff;

  // A full refresh (clears ghosting) every 5, 10, 20 or 50 page turns, or
  // only when a new chapter starts (that one always happens).
  static constexpr int kRefreshChoices = 5;
  static constexpr uint8_t kDefaultRefresh = 2;  // 20: the fixed value before there was a choice
  uint8_t refreshChoice = kDefaultRefresh;

  // Which side button turns forward (the other turns back).
  enum NextButton : uint8_t { kNextRight = 0, kNextLeft = 1 };
  static constexpr int kNextButtonChoices = 2;
  uint8_t nextButtonChoice = kNextRight;

  // A tap in the page's top-right corner: marks the page, or turns it.
  enum Corner : uint8_t { kCornerBookmark = 0, kCornerNextPage = 1 };
  static constexpr int kCornerChoices = 2;
  uint8_t cornerChoice = kCornerBookmark;

  bool footerShown() const { return footerChoice != kFooterOff; }
  bool footerTime() const { return footerChoice == kFooterTimePercent; }
  int refreshEvery() const;  // page turns; 0 = only at chapters
  bool nextIsLeft() const { return nextButtonChoice == kNextLeft; }
  bool cornerMarks() const { return cornerChoice == kCornerBookmark; }

  static const char* footerName(int choice);
  static const char* refreshName(int choice);  // "20 pages", "Chapters"
  static const char* nextButtonName(int choice);
  static const char* cornerName(int choice);

  bool operator==(const ReadingSettings& o) const {
    return footerChoice == o.footerChoice && refreshChoice == o.refreshChoice &&
           nextButtonChoice == o.nextButtonChoice && cornerChoice == o.cornerChoice;
  }
  bool operator!=(const ReadingSettings& o) const { return !(*this == o); }
};

// Back to the default for anything out of range; true if anything changed.
bool sanitize(ReadingSettings& r);

}  // namespace tome
