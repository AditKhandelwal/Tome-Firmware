#include "Navigator.h"

namespace tome {

Navigator::Navigator(Screen* const* screens, size_t count, ScreenId home)
    : screens_(screens), count_(count), home_(home), current_(home) {}

void Navigator::start() {
  depth_ = 0;
  current_ = home_;
  screens_[current_]->onEnter();
  request(Refresh::Full);
}

void Navigator::handle(const InputEvent& event) {
  Screen* screen = screens_[current_];
  const bool press = event.type == EventType::ButtonPress;
  const bool swipe = event.type == EventType::Swipe;

  if (press && event.button == Button::Home) {
    closeOverlay();
    goHome();
    return;
  }
  const bool edgeSwipe = swipe && event.direction == SwipeDirection::Right && event.x < kBackEdgeWidth;
  const bool leftButton = press && event.button == Button::Left;
  const bool backTap = event.type == EventType::Tap && screen->hasBackButton() && event.x >= kBackButtonX &&
                       event.x < kBackButtonX + kBackButtonW && event.y >= kBackButtonY &&
                       event.y < kBackButtonY + kBackButtonH;

  if (overlayOpen_) {
    // Back closes the overlay (and does nothing else); the rest goes to it.
    if (edgeSwipe || leftButton) {
      closeOverlay();
      return;
    }
    apply(overlay_->onEvent(event));
    return;
  }
  if (swipe && event.direction == SwipeDirection::Down && event.y < kTopEdgeHeight &&
      overlay_ != nullptr) {
    openOverlay();
    return;
  }
  // Back gestures only count in menus; elsewhere the screen gets them.
  if (screen->isMenu() && (edgeSwipe || leftButton || backTap)) {
    if (screen->handleBack()) {
      request(Refresh::Fast);  // e.g. Files went up a folder
    } else {
      back();
    }
    return;
  }
  apply(screen->onEvent(event));
}

void Navigator::openOverlay() {
  if (overlay_ == nullptr || overlayOpen_) return;
  overlayOpen_ = true;
  overlay_->onEnter();
  // Fast: slides over the screen without a flash. It leaves faint ghosts of
  // the Home picture's dither dots under the panel; a full refresh on open
  // didn't clear them either (tried 2026-12-14), so fast it is.
  request(Refresh::Fast);
}

void Navigator::closeOverlay() {
  if (!overlayOpen_) return;
  overlayOpen_ = false;
  overlay_->onExit();
  request(Refresh::Fast);
}

bool Navigator::takeSleepRequest() {
  const bool r = sleepRequested_;
  sleepRequested_ = false;
  return r;
}

void Navigator::open(ScreenId id) {
  if (id >= count_ || id == current_) return;  // unknown screen, or already there

  if (depth_ == kMaxHistory) {
    // History full: drop the oldest entry by moving the rest down one place.
    for (size_t i = 1; i < kMaxHistory; ++i) history_[i - 1] = history_[i];
    --depth_;
  }
  history_[depth_++] = current_;
  switchTo(id);
}

void Navigator::replace(ScreenId id) {
  if (id >= count_ || id == current_) return;
  if (depth_ > 0 && history_[depth_ - 1] == id) {
    back();
    return;
  }
  switchTo(id);
}

void Navigator::back() {
  if (depth_ > 0) {
    switchTo(history_[--depth_]);
  } else if (current_ != home_) {
    // History ran out (oldest entries were dropped): Back lands on Home.
    switchTo(home_);
  }
  // Already Home with no history: nothing to go back to.
}

void Navigator::goHome() {
  depth_ = 0;
  if (current_ != home_) switchTo(home_);
}

void Navigator::redrawCurrent() { request(Refresh::Fast); }

void Navigator::idle() {
  if (overlayOpen_) return;
  apply(screens_[current_]->idle());
}

void Navigator::statusChanged() {
  if (overlayOpen_ || screens_[current_]->redrawsForStatus()) redrawCurrent();
}

Refresh Navigator::takeRefresh() {
  const Refresh r = pending_;
  pending_ = Refresh::None;
  return r;
}

void Navigator::draw(Canvas& canvas) {
  screens_[current_]->draw(canvas);
  if (overlayOpen_) overlay_->draw(canvas);  // on top; it clears its own area
}

void Navigator::switchTo(ScreenId id) {
  screens_[current_]->onExit();
  current_ = id;
  screens_[current_]->onEnter();
  request(Refresh::Full);
}

void Navigator::apply(const Response& response) {
  switch (response.kind) {
    case Response::Kind::Nothing: break;
    case Response::Kind::Redraw: request(Refresh::Fast); break;
    case Response::Kind::Open:  // from the overlay (e.g. its Settings button): close it first
      closeOverlay();
      open(response.target);
      break;
    case Response::Kind::Back: closeOverlay(); back(); break;
    case Response::Kind::Home: closeOverlay(); goHome(); break;
    case Response::Kind::Close: closeOverlay(); break;
    case Response::Kind::Sleep: closeOverlay(); sleepRequested_ = true; break;
    case Response::Kind::Clean: request(Refresh::Full); break;
    case Response::Kind::Replace: closeOverlay(); replace(response.target); break;
  }
}

void Navigator::request(Refresh refresh) {
  // Full beats Fast beats None: a screen change and a redraw in the same
  // round still need the full refresh.
  if (static_cast<uint8_t>(refresh) > static_cast<uint8_t>(pending_)) pending_ = refresh;
}

}  // namespace tome
