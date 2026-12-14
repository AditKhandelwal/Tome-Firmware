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

  // Draw the whole screen. The Navigator calls this after onEnter and after
  // a Redraw response; the caller then refreshes the panel.
  virtual void draw(Canvas& canvas) = 0;
};

}  // namespace tome
