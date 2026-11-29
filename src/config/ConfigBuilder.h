#pragma once

#include "../app/DebugLog.h"
#include "../pipeline/Pipeline.h"
#include "../processors/CapsLockBlocker.h"
#include "../processors/ComboAdvanced.h"
#include "../processors/LayerTriggerBlocker.h"
#include "../processors/ModifierTracker.h"
#include "../processors/Rewire.h"
#include "JsonConfig.h"
#include "ResolvedConfig.h"

#include <memory>

namespace keyflow {

/**
 * @brief Builds Pipeline from a resolved config
 *
 * Processor order matters: Rewire, ModifierTracker, ComboAdvanced,
 * LayerTriggerBlocker, CapsLockBlocker. Within ComboAdvanced the first
 * matching combo wins, so combos are added in config order: noModCombos,
 * then per layer its mappings, then its shiftMappings.
 */
class ConfigBuilder {
  public:
    /**
     * @brief Build pipeline from JSON configuration
     * @return false if the config does not validate (nothing useful is built)
     */
    [[nodiscard]] static bool buildPipeline(const JsonConfig& config, Pipeline& pipeline,
                                            ModifierTracker** modTrackerOut = nullptr) {
        const auto resolved = resolveConfig(config);
        if (!resolved.validation) {
            return false;
        }
        buildPipeline(resolved.config, pipeline, modTrackerOut);
        return true;
    }

    /**
     * @brief Build pipeline from a validated, resolved configuration
     * @param modTrackerOut Optional pointer to receive the ModifierTracker (or nullptr)
     */
    static void buildPipeline(const ResolvedConfig& config, Pipeline& pipeline,
                              ModifierTracker** modTrackerOut = nullptr) {
        // Step 1: Rewire if we have remappings
        if (!config.remaps.empty()) {
            auto rewire = std::make_unique<Rewire>();
            for (const auto& remap : config.remaps) {
                rewire->setMapping(remap.fromScancode, remap.toScancode);
            }
            pipeline.addProcessor(std::move(rewire));
        }

        // Step 2: ModifierTracker (needed for layers, combos and custom modifiers)
        ModifierTracker* modTracker = nullptr;
        if (!config.layers.empty() || !config.noModCombos.empty() ||
            !config.customModifiers.empty()) {
            auto tracker = std::make_unique<ModifierTracker>();
            modTracker = tracker.get();
            for (const auto& customMod : config.customModifiers) {
                tracker->registerCustomModifier(customMod.keyScancode, customMod.bit);
            }
            pipeline.addProcessor(std::move(tracker));
        }
        if (modTrackerOut) {
            *modTrackerOut = modTracker;
        }

        // Step 3: ComboAdvanced if we have combos or layers
        if (!config.noModCombos.empty() || !config.layers.empty()) {
            pipeline.addProcessor(buildCombos(config));
        }

        // Step 4: LayerTriggerBlocker if we have layers or custom modifiers
        if (!config.layers.empty() || !config.customModifiers.empty()) {
            pipeline.addProcessor(buildTriggerBlocker(config));
        }

        // Step 5: CapsLockBlocker if disableCapsLock is enabled
        if (config.disableCapsLock) {
            pipeline.addProcessor(std::make_unique<CapsLockBlocker>());
        }
    }

  private:
    static std::unique_ptr<ComboAdvanced> buildCombos(const ResolvedConfig& config) {
        auto combo = std::make_unique<ComboAdvanced>();
        for (const auto& noModCombo : config.noModCombos) {
            combo->addNoModCombo(noModCombo.keyScancode, noModCombo.outputScancode,
                                 noModCombo.shift);
        }
        for (const auto& layer : config.layers) {
            for (const auto& mapping : layer.mappings) {
                for (const auto& trigger : layer.triggers) {
                    combo->addCombo(trigger.bit, mapping.keyScancode, mapping.outputScancode);
                }
            }
            for (const auto& mapping : layer.shiftMappings) {
                for (const auto& trigger : layer.triggers) {
                    // shiftMappings inject Shift with output but don't require Shift input.
                    // Enables Layer+Key → Shift+Output (e.g., RALT+T → ^). The builder
                    // injects Shift whatever mapping.shift says; see task t93.
                    VERBOSE_LOG("[ConfigBuilder] Registering shift combo: modBit=0x"
                                << std::hex << trigger.bit << " triggerKey=0x"
                                << mapping.keyScancode << " outputKey=0x"
                                << mapping.outputScancode << std::dec
                                << " (trigger=" << trigger.name << " key=" << mapping.key
                                << " output=" << mapping.output << ")\n");
                    combo->addComboWithShift(trigger.bit, mapping.keyScancode,
                                             mapping.outputScancode);
                }
            }
        }
        return combo;
    }

    // Consume layer trigger keys and blocking custom modifiers so they never
    // reach the OS. Standard triggers match the post-Rewire key; custom
    // modifiers match the physical key.
    static std::unique_ptr<LayerTriggerBlocker> buildTriggerBlocker(const ResolvedConfig& config) {
        auto blocker = std::make_unique<LayerTriggerBlocker>();
        for (const auto& layer : config.layers) {
            for (const auto& trigger : layer.triggers) {
                blocker->addTrigger(trigger.name);
            }
        }
        for (const auto& customMod : config.customModifiers) {
            if (customMod.blockOutput) {
                blocker->addPhysicalTrigger(customMod.keyScancode);
            }
        }
        return blocker;
    }
};

} // namespace keyflow
