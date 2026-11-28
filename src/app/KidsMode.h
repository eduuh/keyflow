#pragma once

#include "hardware/KeyEvent.h"
#include "hardware/Scancodes.h"

namespace keyflow {

// Kids mode: physical F12 toggles a lock that swallows every key press.
// Releases still pass through so keys held when the lock engages are not left stuck.
class KidsMode {
  public:
    enum class Verdict { Pass, Drop, Toggled };

    [[nodiscard]] Verdict filter(const KeyEvent& event) noexcept {
        if (!event.native && event.scancode == SC_F12) {
            if (event.action == KeyAction::Press) {
                active_ = !active_;
                return Verdict::Toggled;
            }
            return Verdict::Drop;
        }
        if (!event.native && event.action == KeyAction::Release) {
            return Verdict::Pass;
        }
        return active_ ? Verdict::Drop : Verdict::Pass;
    }

    [[nodiscard]] bool active() const noexcept { return active_; }

  private:
    bool active_ = false;
};

} // namespace keyflow
