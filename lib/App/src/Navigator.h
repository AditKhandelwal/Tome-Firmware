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
// Overlay: one panel (quick settings) can be pulled down over any screen by a
// swipe down that starts at the top edge. While it's open it gets every event
// (it closes itself on a tap below it or a swipe up on it); Back and the Home
// key also close it. It isn't a screen: it never goes in the Back history, and
// drawing paints the current screen first, then the overlay on top.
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

  // A down swipe starting above this y opens the overlay.
  static constexpr int kTopEdgeHeight = 80;

  // screens[i] is screen number i. The array must outlive the Navigator.
  // home is the screen shown at start and on the Home key.
  Navigator(Screen* const* screens, size_t count, ScreenId home);

  // The panel a swipe down from the top opens (nullptr = none). It must
  // outlive the Navigator. Its onEnter/onExit are called as it opens/closes.
  void setOverlay(Screen* overlay) { overlay_ = overlay; }
  bool overlayOpen() const { return overlayOpen_; }
  void openOverlay();
  void closeOverlay();

  // Show the Home screen. Call once at boot.
  void start();

  // Pass one input event: the Home key goes home, everything else goes to
  // the current screen, and its Response is carried out.
  void handle(const InputEvent& event);

  // The same actions a screen can ask for, usable directly (e.g. by tests or
  // by main.cpp when it wakes up).
  void open(ScreenId id);
  // Leave this screen for `id` without remembering this one: Back from `id`
  // goes where Back from here would have. If `id` is the screen before this
  // one, that's just Back (no second copy in the history).
  void replace(ScreenId id);
  void back();
  void goHome();

  // Something outside the screen changed what it shows (the minute ticked
  // over, the battery % moved): redraw it with a fast refresh.
  void redrawCurrent();
  // Nothing is happening: let the current screen do a slice of slow work
  // (Screen::idle). Not while the overlay is open.
  void idle();
  // The same, but only if what's shown displays the time or battery
  // (Screen::redrawsForStatus; an open overlay always does).
  void statusChanged();

  ScreenId current() const { return current_; }
  bool currentIsMenu() const { return screens_[current_]->isMenu(); }
  size_t historyDepth() const { return depth_; }

  // What the panel needs since the last call, then reset to None. If it isn't
  // None, draw the current screen and refresh with this mode.
  Refresh takeRefresh();

  // True once after a screen or the overlay asked to sleep; main.cpp checks it.
  bool takeSleepRequest();

  // Draw the current screen, and the overlay over it if it's open.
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
  Screen* overlay_ = nullptr;
  bool overlayOpen_ = false;
  bool sleepRequested_ = false;
};

}  // namespace tome
