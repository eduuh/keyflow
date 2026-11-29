#include "pipeline/Modifiers.h"
#include <gtest/gtest.h>

using namespace keyflow;

// modifierNameToBit returns None for anything that isn't a known modifier
// name. Boundary behavior: ConfigBuilder relies on a None return to fall
// back to custom-modifier resolution. If this regresses to returning a
// non-zero default, ConfigBuilder would silently pick the wrong bit.
TEST(ModifierNameToBitTest, InvalidNames) {
  EXPECT_EQ(modifierNameToBit(""), ModifierBit::None);
  EXPECT_EQ(modifierNameToBit("INVALID"), ModifierBit::None);
  EXPECT_EQ(modifierNameToBit("SHIFT"), ModifierBit::None);
  EXPECT_EQ(modifierNameToBit("CTRL"), ModifierBit::None);
  EXPECT_EQ(modifierNameToBit("ALT"), ModifierBit::None);
}

// modifierNameToBit is case-sensitive. Configs use "LALT" not "lalt" or
// "Lalt"; if this regressed to case-insensitive, a typo in config wouldn't
// fail loudly.
TEST(ModifierNameToBitTest, CaseSensitive) {
  EXPECT_EQ(modifierNameToBit("lalt"), ModifierBit::None);
  EXPECT_EQ(modifierNameToBit("Lalt"), ModifierBit::None);
  EXPECT_EQ(modifierNameToBit("LShift"), ModifierBit::None);
}

// Compile-time equivalence with the hand-written switches the modifier table
// replaced. Any change to these mappings changes which keys drive layers.
namespace {
using MB = ModifierBit;
constexpr bool sameBit(uint16_t sc, MB bit) {
  return getModifierBit(sc) == bit && isModifierKey(sc) == (bit != MB::None);
}
static_assert(sameBit(SC_LSHIFT, MB::LeftShift) && sameBit(SC_RSHIFT, MB::RightShift));
static_assert(sameBit(SC_LCTRL, MB::LeftCtrl) && sameBit(SC_RCTRL, MB::RightCtrl));
static_assert(sameBit(SC_LALT, MB::LeftAlt) && sameBit(SC_RALT, MB::RightAlt));
static_assert(sameBit(SC_LWIN, MB::LeftWin) && sameBit(SC_RWIN, MB::RightWin));
static_assert(sameBit(SC_PRINTSCREEN, MB::PrintScreen));
static_assert(sameBit(SC_A, MB::None) && sameBit(SC_CAPSLOCK, MB::None) &&
              sameBit(SC_APPS, MB::None) && sameBit(SC_NOP, MB::None));

static_assert(getModifierScancode(MB::LeftShift) == SC_LSHIFT &&
              getModifierScancode(MB::RightShift) == SC_RSHIFT &&
              getModifierScancode(MB::LeftCtrl) == SC_LCTRL &&
              getModifierScancode(MB::RightCtrl) == SC_RCTRL &&
              getModifierScancode(MB::LeftAlt) == SC_LALT &&
              getModifierScancode(MB::RightAlt) == SC_RALT &&
              getModifierScancode(MB::LeftWin) == SC_LWIN &&
              getModifierScancode(MB::RightWin) == SC_RWIN &&
              getModifierScancode(MB::PrintScreen) == SC_PRINTSCREEN);
static_assert(getModifierScancode(MB::None) == 0 && getModifierScancode(MB::Custom1) == 0);

static_assert(modifierNameToBit("LALT") == MB::LeftAlt && modifierNameToBit("MOD12") == MB::LeftAlt);
static_assert(modifierNameToBit("RALT") == MB::RightAlt && modifierNameToBit("MOD11") == MB::RightAlt);
static_assert(modifierNameToBit("LCTRL") == MB::LeftCtrl && modifierNameToBit("MOD13") == MB::LeftCtrl);
static_assert(modifierNameToBit("LWIN") == MB::LeftWin && modifierNameToBit("PRINT") == MB::PrintScreen);
static_assert(modifierNameToBit("LSHIFT") == MB::LeftShift && modifierNameToBit("RSHIFT") == MB::RightShift);
static_assert(modifierNameToBit("RCTRL") == MB::RightCtrl && modifierNameToBit("RWIN") == MB::RightWin);
static_assert(modifierNameToBit("MOD14") == MB::None && modifierNameToBit("LALT ") == MB::None);

static_assert(getCustomModifierBit(0) == MB::None && getCustomModifierBit(-1) == MB::None &&
              getCustomModifierBit(24) == MB::None);
static_assert(getCustomModifierBit(1) == MB::Custom1 && getCustomModifierBit(2) == MB::Custom2 &&
              getCustomModifierBit(9) == MB::Custom9 && getCustomModifierBit(16) == MB::Custom16 &&
              getCustomModifierBit(22) == MB::Custom22 && getCustomModifierBit(23) == MB::Custom23);
} // namespace
