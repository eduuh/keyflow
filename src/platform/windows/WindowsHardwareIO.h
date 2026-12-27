#pragma once

#include "platform/IPlatform.h"
#include "platform/KeyboardSlots.h"

#include <array>
#include <atomic>
#include <chrono>
#include <utility>
#include <vector>

namespace keyflow {

class WindowsHardwareIO final : public IHardwareIO {
  public:
    WindowsHardwareIO() = default;
    ~WindowsHardwareIO() override { shutdown(); }

    // Non-copyable, non-movable: owns Interception driver context.
    // Managed via std::unique_ptr<IHardwareIO> — moving the pointer suffices.
    WindowsHardwareIO(const WindowsHardwareIO&) = delete;
    WindowsHardwareIO& operator=(const WindowsHardwareIO&) = delete;
    WindowsHardwareIO(WindowsHardwareIO&&) = delete;
    WindowsHardwareIO& operator=(WindowsHardwareIO&&) = delete;

    [[nodiscard]] bool initialize() noexcept override;
    void shutdown() noexcept override;
    [[nodiscard]] std::optional<KeyEvent> waitForKey(int timeoutMS = 0) noexcept override;
    void sendKey(uint16_t scancode, bool isDown) noexcept override;
    [[nodiscard]] bool sendEvent(const KeyEvent& event) noexcept override;
    [[nodiscard]] std::vector<uint16_t> takeDisconnectedSources() noexcept override {
        return std::exchange(disconnected_, {});
    }
    [[nodiscard]] size_t takeUnreachableKeyboards() noexcept override {
        return std::exchange(unreachable_, 0);
    }
    [[nodiscard]] bool hasFailed() const noexcept override { return failed_; }
    [[nodiscard]] std::string_view lastError() const noexcept override {
        return failed_ ? "Interception event send failed" : "";
    }
    [[nodiscard]] bool isInitialized() const noexcept override { return initialized_; }

  private:
    void applyFilter() noexcept;
    void pollKeyboards() noexcept;
    [[nodiscard]] bool isAttached(int device) const noexcept;
    [[nodiscard]] bool sendTo(int device, const KeyEvent& event) noexcept;

    KeyboardSlots slots_;
    std::array<bool, KeyboardSlots::COUNT> attached_{};
    std::vector<uint16_t> disconnected_;
    size_t unreachable_ = 0;
    std::chrono::steady_clock::time_point nextPoll_{};
    bool initialized_ = false;
    bool failed_ = false;
    void* context_ = nullptr;
    // Device of the last received stroke; output falls back to it when an
    // event carries no source. Only the main thread touches it.
    std::atomic<int> currentDevice_{0};
};

} // namespace keyflow
