#include "platform/KeyboardSlots.h"

#include <gtest/gtest.h>

using keyflow::KeyboardSlots;

namespace {

KeyboardSlots::Ids slots(const std::wstring &first,
                         const std::wstring &second = L"") {
  KeyboardSlots::Ids ids;
  ids[0] = first;
  ids[1] = second;
  return ids;
}

} // namespace

TEST(KeyboardSlotsTest, ReportsPlugAndUnplug) {
  KeyboardSlots tracker;
  EXPECT_TRUE(tracker.update(slots(L"builtin"), 1).attached);

  auto change = tracker.update(slots(L"builtin", L"usb"), 2);
  EXPECT_TRUE(change.attached);
  EXPECT_TRUE(change.disconnected.empty());

  change = tracker.update(slots(L"builtin"), 1);
  EXPECT_FALSE(change.attached);
  EXPECT_EQ(change.disconnected, std::vector<uint16_t>{2});

  change = tracker.update(slots(L"builtin"), 1);
  EXPECT_FALSE(change.attached);
  EXPECT_TRUE(change.disconnected.empty());
  EXPECT_EQ(change.unreachable, 0u);
}

TEST(KeyboardSlotsTest, ReplacedKeyboardIsBothDisconnectedAndAttached) {
  KeyboardSlots tracker;
  (void)tracker.update(slots(L"builtin", L"usb"), 2);
  const auto change = tracker.update(slots(L"builtin", L"other"), 2);
  EXPECT_TRUE(change.attached);
  EXPECT_EQ(change.disconnected, std::vector<uint16_t>{2});
}

TEST(KeyboardSlotsTest, IgnoresMomentaryShortfallWhilePluggingIn) {
  KeyboardSlots tracker;
  (void)tracker.update(slots(L"builtin"), 1);
  EXPECT_EQ(tracker.update(slots(L"builtin"), 2).unreachable, 0u);
  EXPECT_EQ(tracker.update(slots(L"builtin", L"usb"), 2).unreachable, 0u);
  EXPECT_EQ(tracker.update(slots(L"builtin", L"usb"), 2).unreachable, 0u);
}

TEST(KeyboardSlotsTest, ReportsKeyboardWithoutSlotOnceUntilItLeaves) {
  KeyboardSlots tracker;
  EXPECT_EQ(tracker.update(slots(L"builtin"), 2).unreachable, 0u);
  EXPECT_EQ(tracker.update(slots(L"builtin"), 2).unreachable, 1u);
  EXPECT_EQ(tracker.update(slots(L"builtin"), 2).unreachable, 0u);

  EXPECT_EQ(tracker.update(slots(L"builtin"), 3).unreachable, 0u);
  EXPECT_EQ(tracker.update(slots(L"builtin"), 3).unreachable, 2u);

  EXPECT_EQ(tracker.update(slots(L"builtin"), 1).unreachable, 0u);
  EXPECT_EQ(tracker.update(slots(L"builtin"), 2).unreachable, 0u);
  EXPECT_EQ(tracker.update(slots(L"builtin"), 2).unreachable, 1u);
}
