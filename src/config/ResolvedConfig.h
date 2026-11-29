#pragma once

#include "../pipeline/Modifiers.h"
#include "JsonConfig.h"
#include "KeyNameMapper.h"

#include <cstdint>
#include <string>
#include <unordered_set>
#include <utility>
#include <vector>

namespace keyflow {

/**
 * @brief Validation result
 */
struct ValidationResult {
    bool valid = true;
    std::vector<std::pair<std::string, std::string>> errors; // field, message

    operator bool() const { return valid; }
};

// A JsonConfig with every key name, modifier name and custom-modifier bit
// resolved once. Validation, ConfigBuilder and the behavior enumerator all
// read this instead of resolving names themselves.
//
// Entries whose names do not resolve are left out; the matching errors are in
// ResolveResult::validation. Names are kept for messages and behavior ids.

struct ResolvedRemap {
    std::string from, to;
    uint16_t fromScancode, toScancode;
};

struct ResolvedNoModCombo {
    std::string key, output;
    uint16_t keyScancode, outputScancode;
    bool shift;
};

struct ResolvedCustomModifier {
    std::string key, name;
    uint16_t keyScancode;
    ModifierBit bit; // By declaration order: Custom1, Custom2, ... (None past the limit)
    bool blockOutput;
};

struct ResolvedTrigger {
    std::string name;
    uint32_t bit; // Standard modifier bit, else the custom modifier's bit
};

struct ResolvedLayerMapping {
    std::string key, output;
    uint16_t keyScancode, outputScancode;
    bool shift; // shiftMappings: the config's "shift" flag; mappings: false
};

struct ResolvedLayer {
    std::string name;
    std::vector<ResolvedTrigger> triggers; // Unresolvable triggers are left out
    std::vector<ResolvedLayerMapping> mappings;
    std::vector<ResolvedLayerMapping> shiftMappings;
};

struct ResolvedConfig {
    std::vector<ResolvedRemap> remaps;
    std::vector<ResolvedNoModCombo> noModCombos;
    std::vector<ResolvedCustomModifier> customModifiers;
    std::vector<ResolvedLayer> layers;
    bool disableCapsLock = false;
};

struct ResolveResult {
    ResolvedConfig config; // Complete only when validation.valid
    ValidationResult validation;
};

namespace detail {

// Standard modifier names win over custom modifier names; among custom
// modifiers the first declaration wins. Returns 0 if the name is unknown.
inline uint32_t resolveTriggerBit(const std::string& trigger, const JsonConfig& config) {
    const uint32_t standard = static_cast<uint32_t>(modifierNameToBit(trigger));
    if (standard != 0) {
        return standard;
    }
    for (size_t i = 0; i < config.customModifiers.size(); ++i) {
        if (config.customModifiers[i].modifierName == trigger) {
            return static_cast<uint32_t>(getCustomModifierBit(static_cast<int>(i + 1)));
        }
    }
    return 0;
}

} // namespace detail

/**
 * @brief Resolve and validate a config in one pass
 *
 * Error fields, messages and their order are user-facing; keep them stable.
 */
[[nodiscard]] inline ResolveResult resolveConfig(const JsonConfig& config) {
    ResolveResult out;
    ResolvedConfig& resolved = out.config;
    ValidationResult& result = out.validation;
    const auto fail = [&result](std::string field, std::string message) {
        result.errors.emplace_back(std::move(field), std::move(message));
        result.valid = false;
    };

    // Remappings (keys are unique; parseRemapping drops "_" comment keys)
    for (const auto& [from, to] : config.remapping) {
        const auto fromScancode = KeyNameMapper::nameToScancode(from);
        const auto toScancode = KeyNameMapper::nameToScancode(to);
        if (!fromScancode) {
            fail("remapping." + from, "Unknown key name: '" + from + "'");
        }
        if (!toScancode) {
            fail("remapping." + from, "Unknown target key: '" + to + "'");
        }
        if (fromScancode && toScancode) {
            resolved.remaps.push_back({from, to, *fromScancode, *toScancode});
        }
    }

    // noModCombos
    for (size_t i = 0; i < config.noModCombos.size(); ++i) {
        const auto& combo = config.noModCombos[i];
        const std::string context = "noModCombos[" + std::to_string(i) + "]";
        const auto keyScancode = KeyNameMapper::nameToScancode(combo.key);
        const auto outputScancode = KeyNameMapper::nameToScancode(combo.output);
        if (!keyScancode) {
            fail(context + ".key", "Unknown key name: '" + combo.key + "'");
        }
        if (!outputScancode) {
            fail(context + ".output", "Unknown key name: '" + combo.output + "'");
        }
        if (keyScancode && outputScancode) {
            resolved.noModCombos.push_back(
                {combo.key, combo.output, *keyScancode, *outputScancode, combo.shift});
        }
    }

    // customModifiers
    std::unordered_set<std::string> seenModifierNames;
    for (size_t i = 0; i < config.customModifiers.size(); ++i) {
        const auto& customMod = config.customModifiers[i];
        const std::string context = "customModifiers[" + std::to_string(i) + "]";
        const auto keyScancode = KeyNameMapper::nameToScancode(customMod.key);
        if (!keyScancode) {
            fail(context + ".key", "Unknown key name: '" + customMod.key + "'");
        }
        if (customMod.modifierName.empty()) {
            fail(context + ".modifierName", "Modifier name cannot be empty");
        }
        if (seenModifierNames.count(customMod.modifierName)) {
            fail(context + ".modifierName",
                 "Duplicate modifier name: '" + customMod.modifierName + "'");
        }
        seenModifierNames.insert(customMod.modifierName);

        // Limit to 23 custom modifiers (bits 9-31)
        if (i >= static_cast<size_t>(MAX_CUSTOM_MODIFIERS)) {
            fail(context, "Maximum 23 custom modifiers allowed (limit reached)");
        }
        if (keyScancode) {
            resolved.customModifiers.push_back(
                {customMod.key, customMod.modifierName, *keyScancode,
                 getCustomModifierBit(static_cast<int>(i + 1)), customMod.blockOutput});
        }
    }

    // layers
    for (size_t i = 0; i < config.layers.size(); ++i) {
        const auto& layer = config.layers[i];
        const std::string layerContext = "layers[" + std::to_string(i) + "]";
        ResolvedLayer resolvedLayer;
        resolvedLayer.name = layer.name;

        if (layer.name.empty()) {
            fail(layerContext + ".name", "Layer name cannot be empty");
        }
        if (layer.triggers.empty()) {
            fail(layerContext + ".triggers", "Layer must have at least one trigger");
        }

        for (const auto& trigger : layer.triggers) {
            if (modifierNameToBit(trigger) == ModifierBit::None &&
                seenModifierNames.count(trigger) == 0) {
                fail(layerContext + ".trigger", "Unknown trigger modifier: '" + trigger + "'");
            }
            const uint32_t bit = detail::resolveTriggerBit(trigger, config);
            if (bit != 0) {
                resolvedLayer.triggers.push_back({trigger, bit});
            }
        }

        for (const auto& [from, to] : layer.mappings) {
            const auto fromScancode = KeyNameMapper::nameToScancode(from);
            const auto toScancode = KeyNameMapper::nameToScancode(to);
            if (!fromScancode) {
                fail(layerContext + ".mappings." + from, "Unknown key name: '" + from + "'");
            }
            if (!toScancode) {
                fail(layerContext + ".mappings." + from, "Unknown target key: '" + to + "'");
            }
            if (fromScancode && toScancode) {
                resolvedLayer.mappings.push_back({from, to, *fromScancode, *toScancode, false});
            }
        }

        for (size_t j = 0; j < layer.shiftMappings.size(); ++j) {
            const auto& shiftMapping = layer.shiftMappings[j];
            const std::string context =
                layerContext + ".shiftMappings[" + std::to_string(j) + "]";
            const auto keyScancode = KeyNameMapper::nameToScancode(shiftMapping.key);
            const auto outputScancode = KeyNameMapper::nameToScancode(shiftMapping.output);
            if (!keyScancode) {
                fail(context + ".key", "Unknown key name: '" + shiftMapping.key + "'");
            }
            if (!outputScancode) {
                fail(context + ".output", "Unknown key name: '" + shiftMapping.output + "'");
            }
            if (keyScancode && outputScancode) {
                resolvedLayer.shiftMappings.push_back({shiftMapping.key, shiftMapping.output,
                                                       *keyScancode, *outputScancode,
                                                       shiftMapping.shift});
            }
        }

        resolved.layers.push_back(std::move(resolvedLayer));
    }

    resolved.disableCapsLock = config.disableCapsLock;
    return out;
}

} // namespace keyflow
