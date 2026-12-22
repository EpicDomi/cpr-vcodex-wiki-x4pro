#pragma once

#include <algorithm>

// Which tabs a sliding tab bar shows. The active tab's neighbours stay in view
// while there are more tabs that way: a touch user can only reach a tab that is
// on screen, so stopping at the active tab would leave the rest unreachable.
namespace tabWindow {

inline int firstVisible(const int previousFirst, const int active, const int shown, const int count) {
  if (shown >= count) return 0;
  // With two or fewer slots there is no room for both neighbours; prefer the next one.
  const int before = shown >= 3 ? 1 : 0;
  const int after = shown >= 2 ? 1 : 0;
  int first = previousFirst;
  if (active + after >= first + shown) first = active + after - shown + 1;
  if (active - before < first) first = active - before;
  return std::clamp(first, 0, count - shown);
}

}  // namespace tabWindow
