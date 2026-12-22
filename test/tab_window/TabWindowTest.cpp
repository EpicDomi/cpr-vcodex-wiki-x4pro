#include <activities/TabWindow.h>
#include <gtest/gtest.h>

using tabWindow::firstVisible;

TEST(TabWindow, ShowsEverythingWhenItFits) {
  for (int active = 0; active < 4; ++active) EXPECT_EQ(firstVisible(0, active, 4, 4), 0);
}

// The settings bug: six tabs, four on screen, and only visible tabs can be tapped.
TEST(TabWindow, EveryTabCanBeReachedByTappingVisibleTabs) {
  for (int count = 2; count <= 8; ++count) {
    for (int shown = 2; shown <= count; ++shown) {
      int first = 0;
      int active = 0;
      for (int taps = 0; active < count - 1 && taps < count; ++taps) {
        active = first + shown - 1;  // tap the last visible tab
        first = firstVisible(first, active, shown, count);
      }
      EXPECT_EQ(active, count - 1) << shown << " of " << count;
      // And back again; two slots show only the next tab, so there the swipe goes back.
      if (shown < 3) continue;
      for (int taps = 0; active > 0 && taps < count; ++taps) {
        active = first;
        first = firstVisible(first, active, shown, count);
      }
      EXPECT_EQ(active, 0) << shown << " of " << count;
    }
  }
}

TEST(TabWindow, ActiveTabIsAlwaysVisible) {
  for (int count = 1; count <= 8; ++count) {
    for (int shown = 1; shown <= count; ++shown) {
      for (int previous = 0; previous <= count - shown; ++previous) {
        for (int active = 0; active < count; ++active) {
          const int first = firstVisible(previous, active, shown, count);
          EXPECT_GE(first, 0);
          EXPECT_LE(first + shown, count);
          EXPECT_LE(first, active);
          EXPECT_GT(first + shown, active);
        }
      }
    }
  }
}
