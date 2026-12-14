// Navigator: decides which screen is shown, and remembers where Back goes.
//
// It holds a fixed list of screens (made once at boot) and a small Back
// history of fixed size. Opening a screen remembers the current one; Back
// returns to it; Home forgets the history. If the history is full, the oldest
// entry is dropped, so a long chain of screens can never overflow memory.
//
// It also decides how the panel is refreshed, in one place:
//   - a new screen -> Full refresh (clears ghosting; flashes once)
//   - same screen redrawn -> Fast refresh (~0.56 s on this unit, no flash)
//
// Menus are touch-first. Back works three ways, handled here so every menu
// behaves the same:
//   - swipe right starting at the left edge (left quarter)
//   - the Left button (a fallback: the Home key is on the touch chip, so if
//     touch fails the Left button is still a way out)
//   - a screen answering Response::back() (e.g. the reader menu's "Library")
// The first two only apply when the screen is a menu (Screen::isMenu). On the
// reading page or a Kioku review they go to the screen, which uses them for
// page turns and grading. The Home key goes Home on every screen.
//
// The Power button (sleep) is handled by main.cpp, not here.
//
// Plain C++ only: builds and tests on the computer.

#pragma once

#include <cstddef>
#include <cstdint>

#include "Screen.h"

namespace tome {

enum class Refresh : uint8_t { None, Fast, Full };

class Navigator {
 public:
  static constexpr size_t kMaxHistory = 8;

  // A right swipe starting left of this x (logical pixels: a quarter of the
  // 480-pixel width, as CrossPoint uses) means Back.
  static constexpr int kBackEdgeWidth = 120;

  // screens[i] is screen number i. The array must outlive the Navigator.
  // home is the screen shown at start and on the Home key.
  Navigator(Screen* const* screens, size_t count, ScreenId home);

  // Show the Home screen. Call once at boot.
  void start();

  // Pass one input event: the Home key goes home, everything else goes to
  // the current screen, and its Response is carried out.
  void handle(const InputEvent& event);

  // The same actions a screen can ask for, usable directly (e.g. by tests or
  // by main.cpp when it wakes up).
  void open(ScreenId id);
  void back();
  void goHome();

  // Something outside the screen changed what it shows (the minute ticked
  // over, the battery % moved): redraw it with a fast refresh.
  void redrawCurrent();

  ScreenId current() const { return current_; }
  bool currentIsMenu() const { return screens_[current_]->isMenu(); }
  size_t historyDepth() const { return depth_; }

  // What the panel needs since the last call, then reset to None. If it isn't
  // None, draw the current screen and refresh with this mode.
  Refresh takeRefresh();

  // Draw the current screen.
  void draw(Canvas& canvas);

 private:
  void switchTo(ScreenId id);  // exit the current screen, enter id
  void apply(const Response& response);
  void request(Refresh refresh);  // keep the stronger of pending and refresh

  Screen* const* screens_;
  size_t count_;
  ScreenId home_;
  ScreenId current_;
  ScreenId history_[kMaxHistory] = {};
  size_t depth_ = 0;
  Refresh pending_ = Refresh::None;
};

}  // namespace tome
