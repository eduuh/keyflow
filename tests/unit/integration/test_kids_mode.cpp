#include "app/KidsMode.h"

#include <gtest/gtest.h>

using namespace keyflow;
using V = KidsMode::Verdict;

namespace {

V toggle(KidsMode& kids) {
  const V RESULT = kids.filter(KeyEvent(SC_F12, true));
  EXPECT_EQ(kids.filter(KeyEvent(SC_F12, KeyAction::Repeat)), V::Drop);
  EXPECT_EQ(kids.filter(KeyEvent(SC_F12, false)), V::Drop);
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

TEST(KidsModeTest, F12TogglesAndDropsPressesWhileOn) {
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

TEST(KidsModeTest, F12NeverReachesApps) {
  KidsMode kids;
  (void)toggle(kids);
  (void)toggle(kids);
  EXPECT_FALSE(kids.active());
  EXPECT_EQ(kids.filter(KeyEvent(SC_F12, false)), V::Drop);
}

TEST(KidsModeTest, CtrlAltKNoLongerToggles) {
  KidsMode kids;
  (void)kids.filter(KeyEvent(SC_LCTRL, true));
  (void)kids.filter(KeyEvent(SC_LALT, true));
  EXPECT_EQ(kids.filter(KeyEvent(SC_K, true)), V::Pass);
  EXPECT_FALSE(kids.active());
}
