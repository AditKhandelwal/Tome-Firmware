#include "InputEvent.h"

#include <cstdio>

namespace tome {

const char* buttonName(Button b) {
  switch (b) {
    case Button::Left: return "Left";
    case Button::Right: return "Right";
    case Button::Power: return "Power";
    case Button::Home: return "Home";
  }
  return "?";
}

const char* directionName(SwipeDirection d) {
  switch (d) {
    case SwipeDirection::Up: return "up";
    case SwipeDirection::Down: return "down";
    case SwipeDirection::Left: return "left";
    case SwipeDirection::Right: return "right";
  }
  return "?";
}

void describe(const InputEvent& event, char* out, size_t size) {
  switch (event.type) {
    case EventType::ButtonPress:
      snprintf(out, size, "Press %s", buttonName(event.button));
      return;
    case EventType::ButtonLongPress:
      snprintf(out, size, "Long press %s", buttonName(event.button));
      return;
    case EventType::Tap:
      snprintf(out, size, "Tap %d,%d", event.x, event.y);
      return;
    case EventType::LongTouch:
      snprintf(out, size, "Long touch %d,%d", event.x, event.y);
      return;
    case EventType::Swipe:
      snprintf(out, size, "Swipe %s", directionName(event.direction));
      return;
  }
  snprintf(out, size, "?");
}

}  // namespace tome
