#pragma once

#include "hardware/KeyEvent.h"
#include "hardware/Scancodes.h"

namespace keyflow {

// Kids mode: physical Ctrl+Alt+K toggles a lock that swallows every key press.
// Releases still pass through so keys held when the lock engages are not left stuck.
class KidsMode {
  public:
    enum class Verdict { Pass, Drop, Toggled };

    [[nodiscard]] Verdict filter(const KeyEvent& event) noexcept {
        if (event.native) {
            return active_ ? Verdict::Drop : Verdict::Pass;
        }
        const bool DOWN = event.action != KeyAction::Release;
        if (event.scancode == SC_LCTRL || event.scancode == SC_RCTRL) {
            setHeld(ctrl_, event.scancode, DOWN);
        } else if (event.scancode == SC_LALT || event.scancode == SC_RALT) {
            setHeld(alt_, event.scancode, DOWN);
        } else if (event.scancode == SC_K && event.action == KeyAction::Press && ctrl_ != 0 &&
                   alt_ != 0) {
            active_ = !active_;
            return Verdict::Toggled;
        }
        if (event.action == KeyAction::Release) {
            return Verdict::Pass;
        }
        return active_ ? Verdict::Drop : Verdict::Pass;
    }

    [[nodiscard]] bool active() const noexcept { return active_; }

  private:
    static void setHeld(unsigned& mask, uint16_t key, bool down) noexcept {
        const unsigned BIT = (key == SC_LCTRL || key == SC_LALT) ? 1U : 2U;
        mask = down ? (mask | BIT) : (mask & ~BIT);
    }

    bool active_ = false;
    unsigned ctrl_ = 0;
    unsigned alt_ = 0;
};

} // namespace keyflow
