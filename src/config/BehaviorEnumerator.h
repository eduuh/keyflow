#pragma once

#include "../pipeline/Modifiers.h"
#include "JsonConfig.h"
#include "ResolvedConfig.h"

#include <cstdint>
#include <optional>
#include <string>
#include <vector>

namespace keyflow {

// A Behavior is one observable input → output rule the config promises.
// The test suite walks these, drives each through the real Pipeline, and
// asserts the outcome matches. The config IS the spec.
struct Behavior {
    enum class Kind {
        Remap,             // remapping[K] = K' where K' is a non-modifier key
        ModifierRemap,     // remapping[K] = K' where K' is a modifier key
        NoModCombo,        // noModCombos[i]
        LayerMapping,      // layer.mappings[K] (per trigger)
        LayerShiftMapping, // layer.shiftMappings[i] (per trigger)
        CustomModifier,    // customModifiers[i]
    };

    std::string id; // Stable identifier, e.g. "remap:E"
    Kind kind;
    std::string physicalKeyName; // What the user presses
    uint16_t physicalScancode;
    std::string expectedOutputName; // For Remap/NoModCombo/Layer* kinds
    uint16_t expectedOutputScancode;
    bool expectedInjectShift = false;           // True for shifted combos / shiftMappings
    std::optional<std::string> triggerModifier; // "LALT", "RALT", "SPACE_MOD", etc.
    uint32_t triggerModifierBit = 0;            // Resolved bit; 0 if no trigger
    bool blockOutput = false;                   // For CustomModifier kind
    std::string layerName;                      // For Layer* kinds
    std::string configName;                     // Which config this came from
};

// Walks a resolved config and produces one Behavior per observable
// input→output rule. One mapping with N triggers produces N behaviors (one
// per trigger). Entries that did not resolve are already absent.
inline std::vector<Behavior> enumerateBehaviors(const ResolvedConfig& config,
                                                const std::string& configName = "") {
    std::vector<Behavior> out;

    // 1) Remapping — split into Remap vs ModifierRemap by target scancode.
    for (const auto& remap : config.remaps) {
        Behavior b;
        b.kind = isModifierKey(remap.toScancode) ? Behavior::Kind::ModifierRemap
                                                 : Behavior::Kind::Remap;
        b.id = (b.kind == Behavior::Kind::ModifierRemap ? "modRemap:" : "remap:") + remap.from;
        b.physicalKeyName = remap.from;
        b.physicalScancode = remap.fromScancode;
        b.expectedOutputName = remap.to;
        b.expectedOutputScancode = remap.toScancode;
        b.configName = configName;
        out.push_back(std::move(b));
    }

    // 2) NoModCombos — combo fires only when no modifiers held; may inject shift.
    for (const auto& combo : config.noModCombos) {
        Behavior b;
        b.kind = Behavior::Kind::NoModCombo;
        b.id = "noModCombo:" + combo.key;
        b.physicalKeyName = combo.key;
        b.physicalScancode = combo.keyScancode;
        b.expectedOutputName = combo.output;
        b.expectedOutputScancode = combo.outputScancode;
        b.expectedInjectShift = combo.shift;
        b.configName = configName;
        out.push_back(std::move(b));
    }

    // 3) Layer mappings + shiftMappings — one Behavior per (trigger, mapping) pair.
    for (const auto& layer : config.layers) {
        for (const auto& trigger : layer.triggers) {
            const auto addLayerBehavior = [&](const ResolvedLayerMapping& mapping,
                                              Behavior::Kind kind, const char* prefix) {
                Behavior b;
                b.kind = kind;
                b.id = std::string(prefix) + layer.name + ":" + trigger.name + ":" + mapping.key;
                b.physicalKeyName = mapping.key;
                b.physicalScancode = mapping.keyScancode;
                b.expectedOutputName = mapping.output;
                b.expectedOutputScancode = mapping.outputScancode;
                b.expectedInjectShift = mapping.shift;
                b.triggerModifier = trigger.name;
                b.triggerModifierBit = trigger.bit;
                b.layerName = layer.name;
                b.configName = configName;
                out.push_back(std::move(b));
            };
            for (const auto& mapping : layer.mappings) {
                addLayerBehavior(mapping, Behavior::Kind::LayerMapping, "layer:");
            }
            for (const auto& mapping : layer.shiftMappings) {
                addLayerBehavior(mapping, Behavior::Kind::LayerShiftMapping, "shift:");
            }
        }
    }

    // 4) Custom modifiers — these are inputs the user presses; their "output"
    // is the modifier bit they activate, not a scancode. expectedOutputScancode
    // is left at 0; tests for this kind assert on ModifierTracker state.
    for (const auto& cm : config.customModifiers) {
        Behavior b;
        b.kind = Behavior::Kind::CustomModifier;
        b.id = "customMod:" + cm.name;
        b.physicalKeyName = cm.key;
        b.physicalScancode = cm.keyScancode;
        b.expectedOutputName = cm.name;
        b.expectedOutputScancode = 0;
        b.triggerModifier = cm.name;
        b.triggerModifierBit = static_cast<uint32_t>(cm.bit);
        b.blockOutput = cm.blockOutput;
        b.configName = configName;
        out.push_back(std::move(b));
    }

    return out;
}

// Convenience for callers holding a JsonConfig. Validate first: entries that
// fail to resolve are skipped, not reported.
inline std::vector<Behavior> enumerateBehaviors(const JsonConfig& config,
                                                const std::string& configName = "") {
    return enumerateBehaviors(resolveConfig(config).config, configName);
}

// Returns a human-readable name for a Behavior::Kind. Useful in failure messages.
inline const char* behaviorKindName(Behavior::Kind kind) noexcept {
    switch (kind) {
        case Behavior::Kind::Remap:
            return "Remap";
        case Behavior::Kind::ModifierRemap:
            return "ModifierRemap";
        case Behavior::Kind::NoModCombo:
            return "NoModCombo";
        case Behavior::Kind::LayerMapping:
            return "LayerMapping";
        case Behavior::Kind::LayerShiftMapping:
            return "LayerShiftMapping";
        case Behavior::Kind::CustomModifier:
            return "CustomModifier";
    }
    return "Unknown";
}

} // namespace keyflow
