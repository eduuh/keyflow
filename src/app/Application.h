#pragma once

#include "app/KidsMode.h"
#include "app/OutputDispatcher.h"
#include "pipeline/Pipeline.h"
#include "platform/IPlatform.h"

#include <atomic>
#include <memory>

namespace keyflow {

/**
 * @brief Main application encapsulating keyflow runtime state
 *
 * Encapsulates global state and provides clean lifecycle management.
 * Replaces global variables with RAII pattern.
 *
 * Design:
 * - RAII: Automatic cleanup on destruction
 * - Non-copyable, non-movable: Owns unique hardware resources via unique_ptr;
 *   not movable because external code (signal handlers) holds raw pointer
 * - Exception-safe: Cleanup guaranteed even on exceptions
 * - Privacy-first: No logging, no data collection
 * - Platform-agnostic: Uses IHardwareIO and ISystemTray interfaces
 *
 * Usage:
 *   auto hw = PlatformFactory::createHardwareIO();
 *   auto tray = PlatformFactory::createSystemTray();
 *   Application app(std::move(hw), std::move(tray));
 *   if (!app.initialize("MyApp")) { return 1; }
 *   while (app.isRunning()) { ... main loop ... }
 */
class Application {
  public:
    Application(std::unique_ptr<IHardwareIO> hardware, std::unique_ptr<ISystemTray> sysTray)
        : hardware_(std::move(hardware)), sysTray_(std::move(sysTray)),
          dispatcher_(pipeline_, *hardware_) {}

    ~Application() noexcept { shutdown(); }

    Application(const Application&) = delete;
    Application& operator=(const Application&) = delete;
    Application(Application&&) = delete;            // Not movable: signal handlers hold raw pointer
    Application& operator=(Application&&) = delete; // Not movable: signal handlers hold raw pointer

    /**
     * @brief Initialize the application
     * @return true if successful
     */
    [[nodiscard]] bool initialize(std::string appName) {
        if (!hardware_->initialize()) {
            return false;
        }

        if (!sysTray_->initialize(std::move(appName))) {
            return false;
        }

        return true;
    }

    // Called on the main thread: from the Ctrl+Escape branch, and from the
    // shutdown callback that IPlatformInit::processSignals() runs after a
    // signal or console-ctrl handler sets its pending flag.
    void requestShutdown() noexcept { running_.store(false, std::memory_order_relaxed); }

    [[nodiscard]] bool isRunning() const noexcept {
        return running_.load(std::memory_order_relaxed);
    }

    IHardwareIO& hardware() noexcept { return *hardware_; }
    Pipeline& pipeline() noexcept { return pipeline_; }
    ISystemTray& sysTray() noexcept { return *sysTray_; }
    OutputDispatcher& dispatcher() noexcept { return dispatcher_; }
    KidsMode& kidsMode() noexcept { return kidsMode_; }

    void shutdown() noexcept {
        if (hardware_ && hardware_->isInitialized()) {
            dispatcher_.shutdown();
            hardware_->shutdown();
        }
    }

  private:
    std::unique_ptr<IHardwareIO> hardware_;
    std::unique_ptr<ISystemTray> sysTray_;
    Pipeline pipeline_;
    OutputDispatcher dispatcher_;
    KidsMode kidsMode_;
    std::atomic<bool> running_{true};
};

} // namespace keyflow
