#pragma once
#include <Epub.h>
#include <I18n.h>

#include <string>
#include <vector>

#include "activities/UiListActivity.h"
#include "components/OptionPopup.h"

class EpubReaderMenuActivity final : public UiListActivity {
 public:
  // Menu actions available from the reader menu. Fork entries (quick settings,
  // dictionary history/manager, clippings, page marks, mark-as-finished) plus
  // upstream's in-place night mode / frontlight toggles.
  enum class MenuAction {
    READER_SETTINGS,
    SELECT_CHAPTER,
    FOOTNOTES,
    LOOK_UP_WORD,
    LOOKUP_HISTORY,
    DICTIONARY,
    SEARCH_WIKIPEDIA,
    SEARCH_WIKIPEDIA_WORD,
    SEARCH_WIKIPEDIA_AUTHOR,
    SEARCH_WIKIPEDIA_BOOK_TITLE,
    VIEW_PAGE_MARKS,
    SAVE_PAGE_MARK,
    SAVE_CLIPPING,
    VIEW_CLIPPINGS,
    NIGHT_MODE,
    FRONTLIGHT,
    BLUETOOTH,
    GO_TO_PERCENT,
    AUTO_PAGE_TURN,
    ROTATE_SCREEN,
    SCREENSHOT,
    DISPLAY_QR,
    MARK_AS_FINISHED,
    GO_HOME,
    SYNC,
    DELETE_CACHE,
    TEXT_SETTINGS
  };

  struct MenuItem {
    MenuAction action;
    StrId labelId;
    const char* staticLabel = nullptr;
    const char* label() const { return staticLabel ? staticLabel : I18N.get(labelId); }
  };

  // Bluetooth page turner on/off; shared with the toolbar reader menu's "More" panel.
  static void toggleBluetooth();
  // Shared with the toolbar reader menu's "More" panel (EpubReaderActivity).
  static void buildMenuItems(std::vector<MenuItem>& items, bool hasFootnotes);

  // selectedAction: the row to open on, updated on exit so the menu reopens where it was left.
  explicit EpubReaderMenuActivity(GfxRenderer& renderer, MappedInputManager& mappedInput, const std::string& title,
                                  const int currentPage, const int totalPages, const int bookProgressPercent,
                                  const uint8_t currentOrientation, const bool hasFootnotes,
                                  MenuAction& selectedAction);

  void onEnter() override;
  void onExit() override;
  void render(RenderLock&&) override;
  bool handleHomeGesture() override;
  // Fork: keeps the reader-aware forced refresh / sleep handling while stacked over a book.
  bool isReaderActivity() const override { return true; }
  bool acceptsRemoteInput() const override { return routingReady(); }

 private:
  // Row storage: menuItems is at most MAX_MENU_ITEMS, so a
  // fixed-capacity array avoids any heap allocation for the row list. Labels
  // are set once in the constructor (buildMenuRowItems()); buildScreen()
  // only refreshes rows whose values reflect live state.
  static constexpr size_t MAX_MENU_ITEMS = 24;
  freeink::ui::ListItem menuRowItems[MAX_MENU_ITEMS]{};
  void buildMenuRowItems();

  int listCount() const override { return static_cast<int>(menuItems.size()); }
  void buildScreen(UiScreen& screen) override;
  void activateIndex(int index) override;
  // Popup input runs before any button or touch handling.
  bool handleCustomInput() override;
  // Back closes on RELEASE and Confirm activates on RELEASE; everything else
  // (row navigation, page jumps) falls through to the base handler.
  bool handleButtons() override;
  // Header via GUI.drawHeader inside the safe area for the battery indicator.
  void drawChrome() override;

  void closeCancelled();

  // Fixed menu layout
  std::vector<MenuItem> menuItems;
  MenuAction& selectedAction;

  OptionPopup optionPopup;
  std::string title = "Reader Menu";
  uint8_t pendingOrientation = 0;
  uint8_t selectedPageTurnOption = 0;
  const std::vector<StrId> orientationLabels = {StrId::STR_PORTRAIT, StrId::STR_LANDSCAPE_CW, StrId::STR_INVERTED,
                                                StrId::STR_LANDSCAPE_CCW};
  const std::vector<const char*> pageTurnLabels = {I18N.get(StrId::STR_STATE_OFF), "1", "3", "6", "12"};
  int currentPage = 0;
  int totalPages = 0;
  int bookProgressPercent = 0;
};
