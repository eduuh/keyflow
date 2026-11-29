#pragma once

#include "config/BehaviorEnumerator.h"
#include "config/ResolvedConfig.h"
#include "hardware/Scancodes.h"
#include "platform/IPlatform.h"

#include <optional>
#include <string>

namespace keyflow {

// Checks that a valid config can actually run on this hardware backend.
// Each returns the first problem as the message main() prints, or nullopt.
// They run after `--validate` has returned, so validation stays backend-free.

/**
 * @brief Every output key (and injected Shift) must be one the backend can send
 */
[[nodiscard]] inline std::optional<std::string> checkBackendSupport(const ResolvedConfig& config,
                                                                    const IHardwareIO& hardware) {
    for (const auto& behavior : enumerateBehaviors(config)) {
        if (behavior.kind != Behavior::Kind::CustomModifier &&
            behavior.expectedOutputScancode != SC_NOP &&
            !hardware.supportsKey(behavior.expectedOutputScancode)) {
            return "[Config] Unsupported output: " + behavior.expectedOutputName;
        }
        if (behavior.expectedInjectShift && !hardware.supportsKey(SC_LSHIFT)) {
            return std::string("[Config] Backend cannot inject Shift");
        }
    }
    return std::nullopt;
}

/**
 * @brief The Linux backend cannot run a shiftMapping that asks for no Shift
 */
[[nodiscard]] inline std::optional<std::string>
checkLinuxShiftMappings(const ResolvedConfig& config) {
    for (const auto& layer : config.layers) {
        for (const auto& mapping : layer.shiftMappings) {
            if (!mapping.shift) {
                return std::string("[Config] Linux cannot activate shiftMappings with shift=false");
            }
        }
    }
    return std::nullopt;
}

} // namespace keyflow
