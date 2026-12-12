#include "DictionaryActivity.h"

#include <GfxRenderer.h>
#include <I18n.h>
#include <freertos/FreeRTOS.h>
#include <freertos/task.h>

#include <algorithm>
#include <cstring>

#include "CrossPointSettings.h"
#include "DictionaryHistory.h"
#include "MappedInputManager.h"
#include "components/UITheme.h"
#include "fontIds.h"
#include "util/Dictionary.h"
#include "util/HeaderDateUtils.h"

namespace fui = freeink::ui;

namespace {
constexpr int DICTIONARY_ACTION_COUNT = 1;
constexpr int ACTION_CLEAR_HISTORY = 0;

void indexBuildYield(void*) { vTaskDelay(1); }

bool isActive(const DictionaryEntry& entry) {
  return strncmp(entry.name.c_str(), SETTINGS.dictionaryName, sizeof(SETTINGS.dictionaryName) - 1) == 0;
}
}  // namespace

void DictionaryActivity::onEnter() {
  UiListActivity::onEnter();
  DictionaryRegistry::discover(entries);
  const auto active = std::find_if(entries.begin(), entries.end(), isActive);
  nav.selected =
      active != entries.end() ? static_cast<int>(active - entries.begin()) + DICTIONARY_ACTION_COUNT : 0;
  rebuildRows();
}

void DictionaryActivity::onExit() {
  Activity::onExit();
  rowItems.clear();
  entries.clear();
}

// Rows: clear history, then one per installed dictionary. Rebuilt whenever the
// active dictionary changes, never from buildScreen().
void DictionaryActivity::rebuildRows() {
  rowItems.clear();
  rowItems.reserve(DICTIONARY_ACTION_COUNT + entries.size());

  fui::ListItem clearHistory;
  clearHistory.label = tr(STR_CLEAR_HISTORY);
  clearHistory.actionValue = ACTION_CLEAR_HISTORY;
  rowItems.push_back(clearHistory);

  for (size_t i = 0; i < entries.size(); ++i) {
    fui::ListItem item;
    item.label = entries[i].name.c_str();
    item.value = isActive(entries[i]) ? tr(STR_DICTIONARY_ACTIVE) : nullptr;
    item.actionValue = static_cast<int16_t>(DICTIONARY_ACTION_COUNT + i);
    rowItems.push_back(item);
  }
}

void DictionaryActivity::activateIndex(const int index) {
  if (index < 0 || index >= listCount()) return;
  app.clearTapFlash();
  nav.selected = index;
  selectIndex(index);
}

void DictionaryActivity::showMessage(const char* message, const unsigned long ms) {
  GUI.drawPopup(renderer, message);
  renderer.displayBuffer(HalDisplay::FAST_REFRESH);
  delay(ms);
  requestUpdate();
}

void DictionaryActivity::selectIndex(const int index) {
  if (index == ACTION_CLEAR_HISTORY) {
    DictionaryHistory::clear();
    showMessage(tr(STR_CLEAR_HISTORY), 650);
    return;
  }

  const int dictionaryIndex = index - DICTIONARY_ACTION_COUNT;
  if (dictionaryIndex < 0 || dictionaryIndex >= static_cast<int>(entries.size())) return;
  const auto& entry = entries[dictionaryIndex];
  if (entry.name.size() >= sizeof(SETTINGS.dictionaryName)) {
    showMessage(tr(STR_DICT_ERROR), 1100);
    return;
  }

  // Build the index sidecars now, so the first lookup in a book is quick.
  {
    RenderLock lock(*this);
    GUI.drawPopup(renderer, tr(STR_DICT_INDEXING));
  }
  Dictionary dict;
  bool ready = dict.open(entry.name.c_str());
  if (ready && dict.needsIndex()) ready = dict.buildIndex(&indexBuildYield, nullptr);
  if (ready) {
    strncpy(SETTINGS.dictionaryName, entry.name.c_str(), sizeof(SETTINGS.dictionaryName) - 1);
    SETTINGS.dictionaryName[sizeof(SETTINGS.dictionaryName) - 1] = '\0';
    SETTINGS.saveToFile();
  }
  {
    RenderLock lock(*this);
    rebuildRows();
  }
  showMessage(ready ? tr(STR_DICTIONARY_READY) : tr(STR_DICTIONARY_PREPARE_FAILED), 900);
}

void DictionaryActivity::drawChrome() {
  HeaderDateUtils::drawHeaderWithDate(renderer, tr(STR_DICTIONARY),
                                      SETTINGS.dictionaryName[0] != '\0' ? SETTINGS.dictionaryName : nullptr);
}

void DictionaryActivity::buildScreen(UiScreen& screen) {
  const auto& metrics = UITheme::getInstance().getMetrics();
  screen.setContentMarginFromScreen(fui::Insets{static_cast<int16_t>(metrics.topPadding + metrics.headerHeight), 0,
                                                static_cast<int16_t>(metrics.buttonHintsHeight), 0});
  screen.spacer(static_cast<int16_t>(metrics.verticalSpacing));

  if (entries.empty()) {
    // No dictionaries: the clear-history row stays, the hint sits underneath.
    fui::TextStyle note = screen.theme().smallText;
    note.align = fui::TextAlign::Center;
    const int16_t lh = screen.target().lineHeight(note.font);
    fui::Rect band = screen.takeBottom(static_cast<int16_t>(lh * 2), static_cast<int16_t>(metrics.verticalSpacing));
    screen.target().text(fui::Rect{band.x, band.y, band.width, lh}, tr(STR_NO_DICTIONARIES), note);
    screen.target().text(fui::Rect{band.x, static_cast<int16_t>(band.y + lh), band.width, lh}, "/dictionaries/<name>/",
                         note);
  }

  fui::ListProps props;
  props.items = rowItems.data();
  props.count = static_cast<uint16_t>(rowItems.size());
  props.action = ACTION_ROW;
  props.inputMask = fui::InputTouch;  // physical buttons stay in loop()
  props.valueInset = 8;
  fui::TextStyle label = screen.theme().smallText;
  label.bold = true;
  props.labelText = label;
  syncListViewport(screen, props);
  screen.list(props);
}
