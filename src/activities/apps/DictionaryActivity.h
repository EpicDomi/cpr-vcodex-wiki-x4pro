#pragma once

#include <vector>

#include "activities/UiListActivity.h"
#include "util/DictionaryRegistry.h"

// Dictionary manager: a clear-history row followed by one row per installed
// dictionary (/dictionaries/<name>/); activating a dictionary makes it the
// active one (SETTINGS.dictionaryName) and builds its index.
class DictionaryActivity final : public UiListActivity {
 public:
  explicit DictionaryActivity(GfxRenderer& renderer, MappedInputManager& mappedInput)
      : UiListActivity("Dictionary", renderer, mappedInput) {}

  void onEnter() override;
  void onExit() override;

 private:
  std::vector<DictionaryEntry> entries;
  std::vector<freeink::ui::ListItem> rowItems;

  void rebuildRows();
  void selectIndex(int index);
  void showMessage(const char* message, unsigned long ms);

  int listCount() const override { return static_cast<int>(rowItems.size()); }
  void buildScreen(UiScreen& screen) override;
  void activateIndex(int index) override;
  void drawChrome() override;
};
