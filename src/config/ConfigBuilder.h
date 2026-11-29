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
#include <optional>

namespace keyflow {

/**
 * @brief A built pipeline plus its ModifierTracker (nullptr when the config
 * needs none). The tracker is owned by the pipeline and stays valid when the
 * pipeline is moved.
 */
struct BuiltPipeline {
    Pipeline pipeline;
    ModifierTracker* modifierTracker = nullptr;
};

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
     * @brief Build a pipeline from JSON configuration
     * @return nullopt if the config does not validate
     */
    [[nodiscard]] static std::optional<BuiltPipeline> build(const JsonConfig& config) {
        const auto resolved = resolveConfig(config);
        if (!resolved.validation) {
            return std::nullopt;
        }
        return build(resolved.config);
    }

    /**
     * @brief Build a pipeline from a validated, resolved configuration
     */
    [[nodiscard]] static BuiltPipeline build(const ResolvedConfig& config) {
        BuiltPipeline built;
        Pipeline& pipeline = built.pipeline;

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
        built.modifierTracker = modTracker;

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
        return built;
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
