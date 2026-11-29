#pragma once

#include "../app/DebugLog.h"
#include "../pipeline/IProcessor.h"
#include "../pipeline/Modifiers.h"

#include <cstdint>
#include <vector>

namespace keyflow {

/**
 * @brief Advanced combo processor with key sequence output
 *
 * Outputs a single key, optionally with injected Shift (e.g., Shift+1 for !).
 *
 * Combos match the physical key (ctx.scancode, before Rewire) and live in one
 * flat vector scanned linearly per event. Typical configs have <50 combos; a
 * contiguous scan is cache-friendlier than hashing.
 */
class ComboAdvanced : public IProcessor {
  public:
    struct KeyAction {
        uint16_t scancode;
        bool withShift;

        KeyAction(uint16_t sc, bool shift = false) : scancode(sc), withShift(shift) {}
    };

    struct ComboMapping {
        uint32_t requiredModifiers;    // Modifiers that must be held
        uint32_t blockedModifiers;     // Modifiers that must NOT be held
        uint16_t triggerKey;           // Key that triggers
        KeyAction output;              // Output key

        ComboMapping(uint32_t reqMods, uint32_t blockMods, uint16_t trigger, KeyAction out)
            : requiredModifiers(reqMods), blockedModifiers(blockMods), triggerKey(trigger),
              output(out) {}
    };

    void addCombo(uint32_t modifiers, uint16_t triggerKey, uint16_t outputKey) {
        combos_.emplace_back(modifiers, 0, triggerKey, KeyAction(outputKey, false));
    }

    void addComboWithShift(uint32_t modifiers, uint16_t triggerKey, uint16_t outputKey) {
        combos_.emplace_back(modifiers, 0, triggerKey, KeyAction(outputKey, true));
    }

    // Matching the physical key avoids double-transformation when a remap
    // targets a key with a noModCombo defined.
    void addNoModCombo(uint16_t triggerKey, uint16_t outputKey, bool withShift = false) {
        combos_.emplace_back(0, 0xFFFFFFFF, triggerKey, KeyAction(outputKey, withShift));
    }

    void addCombo(std::string_view modName, uint16_t triggerKey, uint16_t outputKey) {
        addCombo(static_cast<uint32_t>(modifierNameToBit(modName)), triggerKey, outputKey);
    }

    void addComboWithShift(std::string_view modName, uint16_t triggerKey, uint16_t outputKey) {
        addComboWithShift(static_cast<uint32_t>(modifierNameToBit(modName)), triggerKey,
                          outputKey);
    }

    bool process(Context& ctx) override {
        if (ctx.isDown) {
            VERBOSE_LOG("[Combo] scancode=0x" << std::hex << ctx.scancode << " output=0x"
                                              << ctx.outputScancode << " mods=0x" << ctx.modifiers
                                              << std::dec << "\n");
        }
        if (matchAndApply(ctx, combos_, ctx.scancode)) {
            if (ctx.isDown) {
                VERBOSE_LOG("[Combo] MATCH (physical) -> output=0x"
                            << std::hex << ctx.outputScancode << std::dec
                            << " injectShift=" << ctx.injectShift << "\n");
            }
        }
        return true;
    }

  private:
    std::vector<ComboMapping> combos_;

    static bool matchesCombo(const Context& ctx, const ComboMapping& combo) noexcept {
        if ((ctx.modifiers & combo.requiredModifiers) != combo.requiredModifiers) {
            return false;
        }
        if (combo.blockedModifiers != 0 && (ctx.modifiers & combo.blockedModifiers) != 0) {
            return false;
        }
        return true;
    }

    static void applyCombo(Context& ctx, const ComboMapping& combo) noexcept {
        const auto& action = combo.output;
        ctx.outputScancode = action.scancode;
        ctx.action = Action::Replace;
        ctx.injectShift = action.withShift;
        ctx.cleanupInjectedShift = action.withShift;
    }

    static bool matchAndApply(Context& ctx, const std::vector<ComboMapping>& combos,
                              uint16_t key) noexcept {
        for (const auto& combo : combos) {
            if (combo.triggerKey == key && matchesCombo(ctx, combo)) {
                applyCombo(ctx, combo);
                return true;
            }
        }
        return false;
    }
};

} // namespace keyflow
