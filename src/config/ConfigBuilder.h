#pragma once

#include "../app/DebugLog.h"
#include "../pipeline/Pipeline.h"
#include "../processors/CapsLockBlocker.h"
#include "../processors/ComboAdvanced.h"
#include "../processors/LayerTriggerBlocker.h"
#include "../processors/ModifierTracker.h"
#include "../processors/Rewire.h"
#include "JsonConfig.h"
#include "KeyNameMapper.h"

#include <iostream>
#include <memory>

namespace keyflow {

/**
 * @brief Builds Pipeline from JsonConfig
 */
class ConfigBuilder {
  public:
    /**
     * @brief Build pipeline from JSON configuration
     * @param config JsonConfig structure
     * @param pipeline Pipeline to populate
     * @param modTrackerOut Optional pointer to receive ModifierTracker pointer
     * @return true if successful, false otherwise
     */
    [[nodiscard]] static bool buildPipeline(const JsonConfig& config, Pipeline& pipeline,
                                            ModifierTracker** modTrackerOut = nullptr) {
        // Step 1: Add Rewire processor if we have remappings
        if (!config.remapping.empty()) {
            if (!addRewireProcessor(config, pipeline)) {
                return false;
            }
        }

        // Step 2: Add ModifierTracker (needed for layers)
        ModifierTracker* modTrackerPtr = nullptr;
        if (!config.layers.empty() || !config.noModCombos.empty() ||
            !config.customModifiers.empty()) {
            auto modTracker = std::make_unique<ModifierTracker>();
            modTrackerPtr = modTracker.get(); // Keep pointer for custom modifier registration
            pipeline.addProcessor(std::move(modTracker));
        }

        // Store ModifierTracker pointer if requested
        if (modTrackerOut) {
            *modTrackerOut = modTrackerPtr;
        }

        // Step 2.5: Register custom modifiers
        if (!config.customModifiers.empty() && modTrackerPtr) {
            if (!registerCustomModifiers(config, modTrackerPtr)) {
                return false;
            }
        }

        // Step 3: Add ComboAdvanced processor if we have combos or layers
        if (!config.noModCombos.empty() || !config.layers.empty()) {
            if (!addComboProcessor(config, pipeline, modTrackerPtr)) {
                return false;
            }
        }

        // Step 4: Add LayerTriggerBlocker if we have layers or custom modifiers
        if (!config.layers.empty() || !config.customModifiers.empty()) {
            addLayerTriggerBlocker(config, pipeline);
        }

        // Step 4.5: Add CapsLockBlocker if disableCapsLock is enabled
        if (config.disableCapsLock) {
            pipeline.addProcessor(std::make_unique<CapsLockBlocker>());
        }

        return true;
    }

  private:
    /**
     * @brief Register custom modifiers with ModifierTracker
     */
    static bool registerCustomModifiers(const JsonConfig& config, ModifierTracker* modTracker) {
        for (size_t i = 0; i < config.customModifiers.size(); ++i) {
            const auto& customMod = config.customModifiers[i];

            auto keyScancode = KeyNameMapper::nameToScancode(customMod.key);
            if (!keyScancode) {
                std::cerr << "[Config] ERROR: Unknown key name '" << customMod.key << "'\n";
                return false;
            }

            // Assign custom modifier bit (1-based index, up to 23 custom modifiers)
            ModifierBit modBit = getCustomModifierBit(static_cast<int>(i + 1));
            if (modBit == ModifierBit::None) {
                std::cerr << "[Config] ERROR: Too many custom modifiers (max 23)\n";
                return false;
            }

            modTracker->registerCustomModifier(*keyScancode, customMod.modifierName, modBit);
        }
        return true;
    }

    /**
     * @brief Add Rewire processor with remappings
     */
    static bool addRewireProcessor(const JsonConfig& config, Pipeline& pipeline) {
        auto rewire = std::make_unique<Rewire>();

        for (const auto& [keyName, targetName] : config.remapping) {
            auto keyScancode = KeyNameMapper::nameToScancode(keyName);
            auto targetScancode = KeyNameMapper::nameToScancode(targetName);

            if (!keyScancode) {
                std::cerr << "[Config] ERROR: Unknown key name '" << keyName << "'\n";
                return false;
            }

            if (!targetScancode) {
                std::cerr << "[Config] ERROR: Unknown target name '" << targetName << "'\n";
                return false;
            }

            rewire->setMapping(*keyScancode, *targetScancode);
        }

        pipeline.addProcessor(std::move(rewire));
        return true;
    }

    // Resolve a trigger name (e.g. "LALT", "SPACE_MOD") to its modifier bit.
    // Checks standard modifiers first, then custom modifiers via the tracker.
    // Returns 0 if unknown — caller should treat that as a config error.
    static uint32_t resolveTriggerBit(const std::string& trigger,
                                      const ModifierTracker* modTracker) noexcept {
        uint32_t modBit = static_cast<uint32_t>(modifierNameToBit(trigger));
        if (modBit != 0) {
            return modBit;
        }
        if (modTracker != nullptr) {
            return static_cast<uint32_t>(modTracker->resolveCustomModifier(trigger));
        }
        return 0;
    }

    static bool appendNoModCombos(ComboAdvanced& combo, const JsonConfig& config) {
        for (const auto& noModCombo : config.noModCombos) {
            auto keyScancode = KeyNameMapper::nameToScancode(noModCombo.key);
            auto outputScancode = KeyNameMapper::nameToScancode(noModCombo.output);
            if (!keyScancode) {
                std::cerr << "[Config] ERROR: Unknown key '" << noModCombo.key << "'\n";
                return false;
            }
            if (!outputScancode) {
                std::cerr << "[Config] ERROR: Unknown output '" << noModCombo.output << "'\n";
                return false;
            }
            combo.addNoModCombo(*keyScancode, *outputScancode, noModCombo.shift);
        }
        return true;
    }

    static bool appendLayerMappings(ComboAdvanced& combo, const Layer& layer,
                                    const ModifierTracker* modTracker) {
        for (const auto& [keyName, targetName] : layer.mappings) {
            auto keyScancode = KeyNameMapper::nameToScancode(keyName);
            auto targetScancode = KeyNameMapper::nameToScancode(targetName);
            if (!keyScancode) {
                std::cerr << "[Config] ERROR: Unknown key '" << keyName << "'\n";
                return false;
            }
            if (!targetScancode) {
                std::cerr << "[Config] ERROR: Unknown target '" << targetName << "'\n";
                return false;
            }
            for (const auto& trigger : layer.triggers) {
                uint32_t modBit = resolveTriggerBit(trigger, modTracker);
                if (modBit == 0) {
                    std::cerr << "[Config] ERROR: Unknown trigger modifier '" << trigger << "'\n";
                    return false;
                }
                combo.addCombo(modBit, *keyScancode, *targetScancode);
            }
        }
        return true;
    }

    static bool appendLayerShiftMappings(ComboAdvanced& combo, const Layer& layer,
                                         const ModifierTracker* modTracker) {
        for (const auto& shiftMapping : layer.shiftMappings) {
            auto keyScancode = KeyNameMapper::nameToScancode(shiftMapping.key);
            auto outputScancode = KeyNameMapper::nameToScancode(shiftMapping.output);
            if (!keyScancode) {
                std::cerr << "[Config] ERROR: Unknown key '" << shiftMapping.key << "'\n";
                return false;
            }
            if (!outputScancode) {
                std::cerr << "[Config] ERROR: Unknown output '" << shiftMapping.output << "'\n";
                return false;
            }
            for (const auto& trigger : layer.triggers) {
                uint32_t modBit = resolveTriggerBit(trigger, modTracker);
                if (modBit == 0) {
                    std::cerr << "[Config] ERROR: Unknown trigger modifier '" << trigger << "'\n";
                    return false;
                }
                // shiftMappings inject Shift with output but don't require Shift input.
                // Enables Layer+Key → Shift+Output (e.g., RALT+T → ^).
                VERBOSE_LOG("[ConfigBuilder] Registering shift combo: modBit=0x"
                            << std::hex << modBit << " triggerKey=0x" << *keyScancode
                            << " outputKey=0x" << *outputScancode << std::dec
                            << " (trigger=" << trigger << " key=" << shiftMapping.key
                            << " output=" << shiftMapping.output << ")\n");
                combo.addComboWithShift(modBit, *keyScancode, *outputScancode);
            }
        }
        return true;
    }

    // Orchestrates the ComboAdvanced setup: noModCombos first, then each
    // layer's regular mappings, then each layer's shift mappings. Returns
    // false on the first config error so the caller can report it cleanly.
    static bool addComboProcessor(const JsonConfig& config, Pipeline& pipeline,
                                  ModifierTracker* modTracker) {
        auto combo = std::make_unique<ComboAdvanced>();

        if (!appendNoModCombos(*combo, config)) {
            return false;
        }

        for (const auto& layer : config.layers) {
            if (!appendLayerMappings(*combo, layer, modTracker)) {
                return false;
            }
            if (!appendLayerShiftMappings(*combo, layer, modTracker)) {
                return false;
            }
        }

        pipeline.addProcessor(std::move(combo));
        return true;
    }

    /**
     * @brief Add LayerTriggerBlocker to consume layer trigger keys and custom modifiers
     */
    static void addLayerTriggerBlocker(const JsonConfig& config, Pipeline& pipeline) {
        auto blocker = std::make_unique<LayerTriggerBlocker>();

        // Block ALL layer triggers so they don't reach the OS. The blocker
        // stores them in a set, so repeated triggers across layers are harmless.
        for (const auto& layer : config.layers) {
            for (const auto& trigger : layer.triggers) {
                blocker->addTrigger(trigger);
            }
        }

        // Add custom modifiers with blockOutput=true
        for (const auto& customMod : config.customModifiers) {
            if (customMod.blockOutput) {
                auto keyScancode = KeyNameMapper::nameToScancode(customMod.key);
                if (keyScancode) {
                    blocker->addPhysicalTrigger(*keyScancode);
                }
            }
        }

        pipeline.addProcessor(std::move(blocker));
    }
};

} // namespace keyflow
