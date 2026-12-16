#include "ReadingSettings.h"

namespace tome {

namespace {
const uint8_t kRefreshTurns[ReadingSettings::kRefreshChoices] = {5, 10, 20, 50, 0};
const char* const kRefreshNames[ReadingSettings::kRefreshChoices] = {"5 pages", "10 pages", "20 pages", "50 pages",
                                                                     "Chapters"};
const char* const kFooterNames[ReadingSettings::kFooterChoices] = {"Off", "%", "Time + %"};
const char* const kNextNames[ReadingSettings::kNextButtonChoices] = {"Right", "Left"};
const char* const kCornerNames[ReadingSettings::kCornerChoices] = {"Bookmark", "Next page"};

int pick(int choice, int count, int fallback) { return choice >= 0 && choice < count ? choice : fallback; }
}  // namespace

int ReadingSettings::refreshEvery() const { return kRefreshTurns[pick(refreshChoice, kRefreshChoices, kDefaultRefresh)]; }
const char* ReadingSettings::footerName(int c) { return kFooterNames[pick(c, kFooterChoices, kFooterOff)]; }
const char* ReadingSettings::refreshName(int c) { return kRefreshNames[pick(c, kRefreshChoices, kDefaultRefresh)]; }
const char* ReadingSettings::nextButtonName(int c) { return kNextNames[pick(c, kNextButtonChoices, kNextRight)]; }
const char* ReadingSettings::cornerName(int c) { return kCornerNames[pick(c, kCornerChoices, kCornerBookmark)]; }

bool sanitize(ReadingSettings& r) {
  const ReadingSettings before = r;
  if (r.footerChoice >= ReadingSettings::kFooterChoices) r.footerChoice = ReadingSettings::kFooterOff;
  if (r.refreshChoice >= ReadingSettings::kRefreshChoices) r.refreshChoice = ReadingSettings::kDefaultRefresh;
  if (r.nextButtonChoice >= ReadingSettings::kNextButtonChoices) r.nextButtonChoice = ReadingSettings::kNextRight;
  if (r.cornerChoice >= ReadingSettings::kCornerChoices) r.cornerChoice = ReadingSettings::kCornerBookmark;
  return r != before;
}

}  // namespace tome
