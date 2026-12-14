#include "HoldDetector.h"

namespace tome {

bool HoldDetector::update(uint32_t now, bool pressed) {
  if (!pressed) {  // let go: forget this press
    down_ = false;
    fired_ = false;
    return false;
  }
  if (!down_) {  // a new press starts now
    down_ = true;
    since_ = now;
  }
  if (!fired_ && now - since_ >= holdMs_) {
    fired_ = true;  // only once, however long it stays down
    return true;
  }
  return false;
}

}  // namespace tome
