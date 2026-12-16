// Screen: one thing Tome can show (Home, Files, Settings, Settings > Clock...).
//
// An "app" is just the first screen you open (the Settings app opens the
// Settings screen); its inner pages are screens too, so Back works the same
// way everywhere.
//
// Every screen is created once at boot and never deleted. Leaving a screen
// doesn't destroy it, so coming back with Back finds it as you left it (same
// folder, same scroll position), and nothing is allocated while Tome runs.
//
// Plain C++ only: no Arduino or FreeInk includes, so this builds and tests on
// the computer too.

#pragma once

#include <cstdint>

#include "Canvas.h"
#include "InputEvent.h"

namespace tome {

// A screen's number: its position in the list given to the Navigator.
using ScreenId = uint8_t;

// The back arrow's tap area, beside the title under the status bar (status
// bar 0-44, titles at baseline 100, the first rows from y 116). Larger than
// the arrow itself, so a finger (~20 px accuracy) can't miss it.
constexpr int kBackButtonX = 0;
constexpr int kBackButtonY = 44;
constexpr int kBackButtonW = 150;
constexpr int kBackButtonH = 68;

// What a screen wants after handling an input event.
struct Response {
  enum class Kind : uint8_t {
    Nothing,  // event ignored, or nothing on screen changed
    Redraw,   // something on this screen changed: draw it again
    Open,     // go to another screen (target); Back returns here
    Back,     // return to the previous screen
    Home,     // return to Home, forgetting the Back history
    Close,    // an overlay (quick settings) closes itself
    Sleep,    // go to sleep now (main.cpp does it: see Navigator::takeSleepRequest)
    Clean,    // redraw with a full refresh, to clear ghosting
    Replace,  // go to another screen (target) INSTEAD of this one: Back then skips this one
  };

  Kind kind = Kind::Nothing;
  ScreenId target = 0;  // only used by Open

  static Response nothing() { return {Kind::Nothing, 0}; }
  static Response redraw() { return {Kind::Redraw, 0}; }
  static Response open(ScreenId id) { return {Kind::Open, id}; }
  static Response back() { return {Kind::Back, 0}; }
  static Response home() { return {Kind::Home, 0}; }
  static Response close() { return {Kind::Close, 0}; }
  static Response sleep() { return {Kind::Sleep, 0}; }
  static Response clean() { return {Kind::Clean, 0}; }
  static Response replace(ScreenId id) { return {Kind::Replace, id}; }
};

class Screen {
 public:
  virtual ~Screen() = default;

  // Called each time this screen becomes the one shown: when opened, and
  // when Back or Home returns to it.
  virtual void onEnter() {}

  // Called when another screen replaces this one (it may come back later).
  virtual void onExit() {}

  // An input event while this screen is shown. The Navigator handles the
  // Back gestures and the Home key itself, so screens never see those.
  virtual Response onEvent(const InputEvent& event) = 0;

  // Menus (Home, Apps, Settings, Files, Library, deck list, pickers, and
  // overlays like the reader menu) get the Back gestures: the left-edge swipe
  // and the Left button. Full-screen app screens (the reading page, a Kioku
  // review) return false: then both gestures come to onEvent instead, so a
  // page turn or a card grade never leaves the screen by accident. The Home
  // key works on every screen either way.
  virtual bool isMenu() const { return true; }

  // A Back gesture on a menu is offered to the screen first: return true if
  // it handled it itself (Files goes up one folder) and the screen should be
  // redrawn; false (the default) and the Navigator goes back a screen.
  virtual bool handleBack() { return false; }

  // Menus that draw the "<" back arrow beside their title (every menu but
  // Home) return true; a tap in the kBackButton area then counts as Back,
  // exactly like the gestures above. Drawing it is the screen's job
  // (Widgets: drawTitle).
  virtual bool hasBackButton() const { return false; }

  // Whether a new minute or battery % should redraw this screen. The reading
  // page says no: refreshing the panel every minute would cost battery and
  // add ghosting, so its footer clock updates on the next page turn instead.
  virtual bool redrawsForStatus() const { return true; }

  // Slow work the screen does when nothing else is happening, a slice at a
  // time (the Library makes one missing book cover per call). main.cpp calls
  // it through Navigator::idle() after the screen has been drawn and no input
  // is waiting. Return redraw() when there's something new to show.
  virtual Response idle() { return Response::nothing(); }

  // Draw the whole screen. The Navigator calls this after onEnter and after
  // a Redraw response; the caller then refreshes the panel.
  virtual void draw(Canvas& canvas) = 0;
};

}  // namespace tome
