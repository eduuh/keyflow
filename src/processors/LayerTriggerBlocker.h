#pragma once

#include "../pipeline/IProcessor.h"
#include "../pipeline/Modifiers.h"

#include <unordered_set>
#include <vector>

namespace keyflow {

/**
 * @brief Blocks layer trigger modifier keys from reaching the OS
 *
 * When a key like LAlt or RAlt is used as a layer trigger,
 * we want to track it as a modifier (for the layer system)
 * but NOT send it to Windows.
 *
 * This processor must come AFTER ModifierTracker so the modifier
 * state is captured, but blocks the trigger keys themselves.
 */
class LayerTriggerBlocker : public IProcessor {
  public:
    /**
     * @brief Add a physical trigger key to block (for custom modifiers)
     * Checks ctx.scancode (before remapping)
     */
    void addPhysicalTrigger(uint16_t scancode) { physicalTriggers_.insert(scancode); }

    /**
     * @brief Add trigger by name (e.g., "LALT", "RALT")
     * Checks ctx.outputScancode (after remapping) for standard layer triggers
     */
    void addTrigger(std::string_view name) {
        ModifierBit modBit = modifierNameToBit(name);
        if (modBit != ModifierBit::None) {
            uint16_t scancode = getModifierScancode(modBit);
            if (scancode != 0) {
                outputTriggers_.insert(scancode);
            }
        }
    }

    bool process(Context& ctx) override {
        // Only block if the key hasn't been processed yet
        if (ctx.action != Action::Forward) {
            return true; // Already handled by another processor
        }

        // Check physical triggers (custom modifiers) - O(1) hash lookup
        if (physicalTriggers_.find(ctx.scancode) != physicalTriggers_.end()) {
            ctx.action = Action::Consume;
            return true;
        }

        // Check output triggers (standard layers) - O(1) hash lookup
        if (outputTriggers_.find(ctx.outputScancode) != outputTriggers_.end()) {
            ctx.action = Action::Consume;
            return true;
        }

        return true; // Continue pipeline
    }

    [[nodiscard]] size_t triggerCount() const noexcept {
        return physicalTriggers_.size() + outputTriggers_.size();
    }

  private:
    std::unordered_set<uint16_t> physicalTriggers_; // Custom modifiers (check ctx.scancode)
    std::unordered_set<uint16_t> outputTriggers_;   // Standard layers (check ctx.outputScancode)
};

} // namespace keyflow
