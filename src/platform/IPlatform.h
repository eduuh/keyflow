#pragma once

#include "hardware/KeyEvent.h"

#include <cstddef>
#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace keyflow {

class IHardwareIO {
  public:
    virtual ~IHardwareIO() = default;
    [[nodiscard]] virtual bool initialize() noexcept = 0;
    virtual void shutdown() noexcept = 0;
    [[nodiscard]] virtual std::optional<KeyEvent> waitForKey(int timeoutMS = 0) noexcept = 0;
    virtual void sendKey(uint16_t scancode, bool isDown) noexcept = 0;
    [[nodiscard]] virtual bool isInitialized() const noexcept = 0;
    [[nodiscard]] virtual bool sendEvent(const KeyEvent& event) noexcept {
        sendKey(event.scancode, event.isDown);
        return isInitialized();
    }
    [[nodiscard]] virtual bool configureDevices(const std::vector<std::string>& devices) {
        return devices.empty();
    }
    [[nodiscard]] virtual bool supportsKey(uint16_t) const noexcept { return true; }
    [[nodiscard]] virtual bool activate() noexcept { return isInitialized(); }
    virtual void requestStop() noexcept {}
    // Hotplug results gathered by waitForKey(); each call returns and clears them.
    // Sources whose keyboard was unplugged, so keys they still hold can be released.
    [[nodiscard]] virtual std::vector<uint16_t> takeDisconnectedSources() noexcept { return {}; }
    // Number of connected keyboards the backend cannot capture; 0 if nothing new.
    [[nodiscard]] virtual size_t takeUnreachableKeyboards() noexcept { return 0; }
    [[nodiscard]] virtual bool hasFailed() const noexcept { return false; }
    [[nodiscard]] virtual std::string_view lastError() const noexcept { return {}; }
};

class ISystemTray {
  public:
    virtual ~ISystemTray() = default;
    [[nodiscard]] virtual bool initialize(std::string appName) = 0;
    virtual void showNotification(std::string_view title, std::string_view message) noexcept = 0;
    [[nodiscard]] virtual bool processMessages() noexcept = 0;
};

class ISingleInstanceLock {
  public:
    virtual ~ISingleInstanceLock() = default;
    [[nodiscard]] virtual bool acquire() noexcept = 0;
    virtual void release() noexcept = 0;
};

class IPlatformInit {
  public:
    virtual ~IPlatformInit() = default;
    // Surface a fatal startup error to the user via the platform's modal UI
    // (MessageBox on Windows). Needed because SUBSYSTEM:WINDOWS swallows
    // stderr when launched from Explorer — without this, init failures look
    // like the exe did nothing.
    virtual void showFatalError(std::string_view message) noexcept = 0;
    using ShutdownCallback = void (*)();
    virtual void installSignalHandlers(ShutdownCallback callback) noexcept = 0;
    virtual void processSignals() noexcept {}
};

} // namespace keyflow
