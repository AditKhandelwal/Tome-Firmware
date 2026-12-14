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

  if (press && event.button == Button::Home) {
    goHome();
    return;
  }
  // Back gestures only count in menus; elsewhere the screen gets them.
  const bool edgeSwipe = event.type == EventType::Swipe &&
                         event.direction == SwipeDirection::Right && event.x < kBackEdgeWidth;
  const bool leftButton = press && event.button == Button::Left;
  if (screen->isMenu() && (edgeSwipe || leftButton)) {
    back();
    return;
  }
  apply(screen->onEvent(event));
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

Refresh Navigator::takeRefresh() {
  const Refresh r = pending_;
  pending_ = Refresh::None;
  return r;
}

void Navigator::draw(Canvas& canvas) { screens_[current_]->draw(canvas); }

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
    case Response::Kind::Open: open(response.target); break;
    case Response::Kind::Back: back(); break;
    case Response::Kind::Home: goHome(); break;
  }
}

void Navigator::request(Refresh refresh) {
  // Full beats Fast beats None: a screen change and a redraw in the same
  // round still need the full refresh.
  if (static_cast<uint8_t>(refresh) > static_cast<uint8_t>(pending_)) pending_ = refresh;
}

}  // namespace tome
