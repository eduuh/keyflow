#include "hardware/Scancodes.h"
#include "processors/ComboAdvanced.h"
#include <gtest/gtest.h>

using namespace keyflow;

// ComboAdvanced matches combos against the physical key (ctx.scancode), not
// the post-Rewire output — the bug-fix from d276816 for noModCombo
// double-transformation.

// A combo matches on the pre-Rewire scancode, ignoring whatever Rewire produced.
TEST(ComboAdvancedTest, MatchPhysicalKey) {
  ComboAdvanced combo;
  combo.addCombo(static_cast<uint32_t>(ModifierBit::LeftAlt), SC_A, SC_LEFT);

  Context ctx;
  ctx.scancode = SC_A;       // Physical key
  ctx.outputScancode = SC_B; // After Rewire (different)
  ctx.isDown = true;
  ctx.modifiers = static_cast<uint32_t>(ModifierBit::LeftAlt);

  combo.process(ctx);

  EXPECT_EQ(ctx.action, Action::Replace);
  EXPECT_EQ(ctx.outputScancode, SC_LEFT);
}

// NoModCombo's blockedModifiers=0xFFFFFFFF semantics: the combo fires ONLY
// when no modifiers are held. If Shift is down, the combo must NOT fire so
// Shift+1 produces ! normally (not whatever the noModCombo says).
TEST(ComboAdvancedTest, NoModComboBlockedByModifier) {
  ComboAdvanced combo;
  combo.addNoModCombo(SC_1, SC_EQUALS, true);

  Context ctx;
  ctx.scancode = SC_1;
  ctx.outputScancode = SC_1;
  ctx.isDown = true;
  ctx.modifiers = static_cast<uint32_t>(ModifierBit::LeftShift);
  ctx.action = Action::Forward;

  combo.process(ctx);

  EXPECT_EQ(ctx.action, Action::Forward);
}
