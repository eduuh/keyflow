#pragma once

#include "../hardware/Scancodes.h"

#include <cstdint>
#include <string_view>

namespace keyflow {

/**
 * @brief Modifier key bit flags
 *
 * Used by ModifierTracker and combo processors to track
 * which modifier keys are currently held down.
 *
 * Each modifier gets a unique bit in a 32-bit bitmask.
 */
enum class ModifierBit : uint32_t {
    LeftShift = 1 << 0,
    RightShift = 1 << 1,
    LeftCtrl = 1 << 2,
    RightCtrl = 1 << 3,
    LeftAlt = 1 << 4,
    RightAlt = 1 << 5,
    LeftWin = 1 << 6,
    RightWin = 1 << 7,
    PrintScreen = 1 << 8,

    // Custom modifiers (bits 9-31 available for user-defined modifiers)
    Custom1 = 1 << 9,
    Custom2 = 1 << 10,
    Custom3 = 1 << 11,
    Custom4 = 1 << 12,
    Custom5 = 1 << 13,
    Custom6 = 1 << 14,
    Custom7 = 1 << 15,
    Custom8 = 1 << 16,
    Custom9 = 1 << 17,
    Custom10 = 1 << 18,
    Custom11 = 1 << 19,
    Custom12 = 1 << 20,
    Custom13 = 1 << 21,
    Custom14 = 1 << 22,
    Custom15 = 1 << 23,
    Custom16 = 1 << 24,
    Custom17 = 1 << 25,
    Custom18 = 1 << 26,
    Custom19 = 1 << 27,
    Custom20 = 1 << 28,
    Custom21 = 1 << 29,
    Custom22 = 1 << 30,
    Custom23 = 1u << 31,

    None = 0,
};

/**
 * @brief Bitwise OR operator for ModifierBit enum
 */
constexpr uint32_t operator|(ModifierBit lhs, ModifierBit rhs) noexcept {
    return static_cast<uint32_t>(lhs) | static_cast<uint32_t>(rhs);
}

/**
 * @brief Bitwise AND operator for ModifierBit enum
 */
constexpr uint32_t operator&(uint32_t lhs, ModifierBit rhs) noexcept {
    return lhs & static_cast<uint32_t>(rhs);
}

/**
 * @brief Bitwise OR assignment for combining modifiers
 */
constexpr uint32_t operator|=(uint32_t& lhs, ModifierBit rhs) noexcept {
    return lhs |= static_cast<uint32_t>(rhs);
}

/**
 * @brief Bitwise AND assignment for masking modifiers
 */
constexpr uint32_t operator&=(uint32_t& lhs, ModifierBit rhs) noexcept {
    return lhs &= static_cast<uint32_t>(rhs);
}

/**
 * @brief One standard modifier: its physical key and its bit.
 */
struct StandardModifier {
    uint16_t scancode;
    ModifierBit bit;
};

/**
 * @brief The standard modifier keys. Single source for scancode <-> bit lookups.
 */
inline constexpr StandardModifier STANDARD_MODIFIERS[] = {
    {SC_LSHIFT, ModifierBit::LeftShift}, {SC_RSHIFT, ModifierBit::RightShift},
    {SC_LCTRL, ModifierBit::LeftCtrl},   {SC_RCTRL, ModifierBit::RightCtrl},
    {SC_LALT, ModifierBit::LeftAlt},     {SC_RALT, ModifierBit::RightAlt},
    {SC_LWIN, ModifierBit::LeftWin},     {SC_RWIN, ModifierBit::RightWin},
    {SC_PRINTSCREEN, ModifierBit::PrintScreen},
};

/**
 * @brief A config name for a standard modifier (layer triggers use these).
 */
struct ModifierName {
    std::string_view name;
    ModifierBit bit;
};

/**
 * @brief Accepted standard modifier names, case-sensitive. MOD11-13 are
 * legacy layer aliases. Custom modifiers are resolved by ModifierTracker.
 */
inline constexpr ModifierName MODIFIER_NAMES[] = {
    {"LALT", ModifierBit::LeftAlt},     {"MOD12", ModifierBit::LeftAlt},
    {"RALT", ModifierBit::RightAlt},    {"MOD11", ModifierBit::RightAlt},
    {"LCTRL", ModifierBit::LeftCtrl},   {"MOD13", ModifierBit::LeftCtrl},
    {"LWIN", ModifierBit::LeftWin},     {"PRINT", ModifierBit::PrintScreen},
    {"LSHIFT", ModifierBit::LeftShift}, {"RSHIFT", ModifierBit::RightShift},
    {"RCTRL", ModifierBit::RightCtrl},  {"RWIN", ModifierBit::RightWin},
};

/**
 * @brief Get modifier bit for a given scancode
 * @return ModifierBit value, or ModifierBit::None if not a modifier
 */
constexpr ModifierBit getModifierBit(uint16_t scancode) noexcept {
    for (const auto& modifier : STANDARD_MODIFIERS) {
        if (modifier.scancode == scancode) {
            return modifier.bit;
        }
    }
    return ModifierBit::None;
}

/**
 * @brief Check if scancode is a modifier key (includes PrintScreen)
 */
constexpr bool isModifierKey(uint16_t scancode) noexcept {
    return getModifierBit(scancode) != ModifierBit::None;
}

/**
 * @brief Get the physical key of a standard modifier bit
 * @return Scancode, or 0 for None, custom or combined bits
 */
constexpr uint16_t getModifierScancode(ModifierBit bit) noexcept {
    for (const auto& modifier : STANDARD_MODIFIERS) {
        if (modifier.bit == bit) {
            return modifier.scancode;
        }
    }
    return 0;
}

/**
 * @brief Standard modifier name to bit (e.g. "LALT" -> LeftAlt)
 * @return ModifierBit value, or ModifierBit::None if not a standard name
 */
constexpr ModifierBit modifierNameToBit(std::string_view modName) noexcept {
    for (const auto& entry : MODIFIER_NAMES) {
        if (entry.name == modName) {
            return entry.bit;
        }
    }
    return ModifierBit::None;
}

inline constexpr int MAX_CUSTOM_MODIFIERS = 23;

/**
 * @brief Get custom modifier bit by index (1-23); Custom1 is bit 9
 * @return ModifierBit value, or ModifierBit::None if out of range
 */
constexpr ModifierBit getCustomModifierBit(int index) noexcept {
    if (index < 1 || index > MAX_CUSTOM_MODIFIERS) {
        return ModifierBit::None;
    }
    return static_cast<ModifierBit>(1u << (8 + index));
}

} // namespace keyflow
