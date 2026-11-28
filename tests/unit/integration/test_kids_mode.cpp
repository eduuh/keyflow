#include "app/KidsMode.h"

#include <gtest/gtest.h>

using namespace keyflow;
using V = KidsMode::Verdict;

namespace {

V toggle(KidsMode& kids) {
  EXPECT_EQ(kids.filter(KeyEvent(SC_LCTRL, true)), kids.active() ? V::Drop : V::Pass);
  EXPECT_EQ(kids.filter(KeyEvent(SC_LALT, true)), kids.active() ? V::Drop : V::Pass);
  const V RESULT = kids.filter(KeyEvent(SC_K, true));
  EXPECT_EQ(kids.filter(KeyEvent(SC_K, false)), V::Pass);
  EXPECT_EQ(kids.filter(KeyEvent(SC_LALT, false)), V::Pass);
  EXPECT_EQ(kids.filter(KeyEvent(SC_LCTRL, false)), V::Pass);
  return RESULT;
}

} // namespace

TEST(KidsModeTest, OffByDefaultPassesEverything) {
  KidsMode kids;
  EXPECT_FALSE(kids.active());
  EXPECT_EQ(kids.filter(KeyEvent(SC_K, true)), V::Pass);
  EXPECT_EQ(kids.filter(KeyEvent(SC_K, KeyAction::Repeat)), V::Pass);
  EXPECT_EQ(kids.filter(KeyEvent(SC_K, false)), V::Pass);
}

TEST(KidsModeTest, CtrlAltKTogglesAndDropsPressesWhileOn) {
  KidsMode kids;
  EXPECT_EQ(toggle(kids), V::Toggled);
  EXPECT_TRUE(kids.active());

  EXPECT_EQ(kids.filter(KeyEvent(SC_A, true)), V::Drop);
  EXPECT_EQ(kids.filter(KeyEvent(SC_A, KeyAction::Repeat)), V::Drop);
  EXPECT_EQ(kids.filter(KeyEvent(SC_A, false)), V::Pass);
  EXPECT_EQ(kids.filter(KeyEvent(SC_ESCAPE, KeyAction::Press, 0, true)), V::Drop);

  EXPECT_EQ(toggle(kids), V::Toggled);
  EXPECT_FALSE(kids.active());
  EXPECT_EQ(kids.filter(KeyEvent(SC_A, true)), V::Pass);
}

TEST(KidsModeTest, RightModifiersAlsoToggle) {
  KidsMode kids;
  (void)kids.filter(KeyEvent(SC_RCTRL, true));
  (void)kids.filter(KeyEvent(SC_RALT, true));
  EXPECT_EQ(kids.filter(KeyEvent(SC_K, true)), V::Toggled);
}

TEST(KidsModeTest, KWithoutBothModifiersDoesNotToggle) {
  KidsMode kids;
  (void)kids.filter(KeyEvent(SC_LCTRL, true));
  EXPECT_EQ(kids.filter(KeyEvent(SC_K, true)), V::Pass);
  (void)kids.filter(KeyEvent(SC_LCTRL, false));
  (void)kids.filter(KeyEvent(SC_LALT, true));
  EXPECT_EQ(kids.filter(KeyEvent(SC_K, true)), V::Pass);
  EXPECT_FALSE(kids.active());
}
