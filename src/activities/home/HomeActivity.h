#pragma once

#include <cstddef>
#include <cstdint>
#include <functional>
#include <string>
#include <vector>

#include "./FileBrowserActivity.h"
#include "RecentBooksStore.h"
#include "activities/Activity.h"
#include "components/CoverGridHomeUi.h"
#include "util/ButtonNavigator.h"

struct Rect;
struct ShortcutDefinition;

// One shortcut row or icon on Home; definition is null for the Apps entry.
struct HomeShortcutEntry {
  const ShortcutDefinition* definition = nullptr;
  bool isAppsHub = false;
  std::string subtitle;    // some read the card, so not on every drawing
  bool accessory = false;  // the daily goal tick
};

class HomeActivity final : public Activity {
  std::unique_ptr<CoverGridHomeUi> coverGridUi;
  ButtonNavigator buttonNavigator;
  int selectorIndex = 0;
  bool recentsLoading = false;
  bool recentsLoaded = false;
  bool firstRenderDone = false;
  bool hasOpdsServers = false;
  // The home "library" slot (index 2) shows OPDS when a server is configured;
  // NONE hides the slot.
  bool hasLibrarySlot() const { return hasOpdsServers; }
  HomeMenuItem slotItem() const { return hasOpdsServers ? HomeMenuItem::OPDS_BROWSER : HomeMenuItem::NONE; }
  bool hasContinueReading = false;
  bool coverRendered = false;      // Track if cover has been rendered once
  bool coverBufferStored = false;  // Track if cover buffer is stored
  uint8_t* coverBuffer = nullptr;  // HomeActivity's own buffer for cover image
  size_t coverBufferSize = 0;      // Bytes allocated to coverBuffer
  // Output polarity the snapshot was taken in (night mode stores images pre-inverted).
  bool coverBufferInverted = false;
  // Logical rect last passed to drawRecentBookCover. The cover snapshot only
  // needs to cover this region, not the entire framebuffer, so we cache the
  // tile instead of all 48 KB. Set in render() before the call.
  int coverRectX = 0;
  int coverRectY = 0;
  int coverRectW = 0;
  int coverRectH = 0;
  int lastCarouselBookIndex = 0;
  int residentCarouselFrameIndex = -1;
  int residentCarouselSelectorIndex = -1;
  uint32_t residentCarouselFrameHash = 0;
  bool residentCarouselFrameValid = false;
  // Fork: fingerprint of the framebuffer as the last carousel render left it.
  uint32_t residentCarouselFrameChecksum = 0;
  int cachedCarouselFrameHashIndex = -1;
  uint32_t cachedCarouselFrameHash = 0;
  bool cachedCarouselFrameHashValid = false;
  std::string carouselCoverLoadAttemptPath;
  bool carouselFramesReady = false;
  std::vector<RecentBook> recentBooks;
  // Built once per visit: Settings and Apps replace this screen, so the order
  // cannot change while it is open.
  std::vector<HomeShortcutEntry> homeEntries;
  // Menu entry to pre-select on entry (set by ActivityManager::goHome when
  // returning from a sub-screen) and whether the first paint should be a
  // HALF refresh (wake from sleep / home gesture) instead of the default.
  const HomeMenuItem initialMenuItem;
  const bool cleanInitialRefresh;
  void onSelectBook(const std::string& path);
  void onFileBrowserOpen();
  void onAppsOpen();
  void onReadingStatsOpen();
  void onSyncDayOpen();
  void onLibraryOpen();
  void onOpdsBrowserOpen();

  int getMenuItemCount() const;
  bool storeCoverBuffer();    // Store frame buffer for cover image
  bool restoreCoverBuffer();  // Restore frame buffer from stored cover
  void freeCoverBuffer();     // Free the stored cover buffer
  void preRenderCarouselFrames();
  bool renderCarouselFrame(int bookIndex);
  bool loadCarouselFrameFromStorage(int bookIndex);
  bool saveCarouselFrameToStorage(int bookIndex);
  void invalidateResidentCarouselFrame();
  void invalidateCarouselFrameHash();
  void requestFreshHomeRender(bool immediate = false);
  void refreshShortcutTexts();
  uint32_t getCachedCarouselFrameHash(int bookIndex);
  void scheduleCarouselCoverLoadIfNeeded();
  void loadRecentBooks(int maxBooks);
  void reloadHomeBooks(int maxBooks);
  // Selector index of the Home shortcut matching a HomeMenuItem (0 when absent).
  int indexForMenuItem(HomeMenuItem item) const;
  // Open whatever selectorIndex points at (book, shortcut, or Apps hub).
  void activateSelection();
  void promptRemoveSelectedBook();
  // Touch handling for the cover tile(s) and the shortcut rows/icons.
  // Returns true when the pass was consumed.
  bool handleTouch();
  // Returns whether a cover-grid book's cover changed (made, or found missing).
  bool loadRecentCovers(int coverHeight);
  bool needsRecentCoverLoad(int coverHeight) const;
  int homeThumbHeight() const;
  void fillCoverGridFromLibrary();
  void resolveGridCoverPaths();
  void loadGridCover(RecentBook& book, int height, bool& showingLoading, Rect& popupRect);

 public:
  explicit HomeActivity(GfxRenderer& renderer, MappedInputManager& mappedInput,
                        HomeMenuItem initialMenuItemValue = HomeMenuItem::NONE, bool cleanInitialRefresh = false)
      : Activity("Home", renderer, mappedInput),
        initialMenuItem(initialMenuItemValue),
        cleanInitialRefresh(cleanInitialRefresh) {}
  void onEnter() override;
  void onExit() override;
  void loop() override;
  void render(RenderLock&&) override;
  bool isHomeActivity() const override { return true; }
  uint8_t getUiTransitionRefreshWeight() const override { return UI_TRANSITION_REFRESH_WEIGHT_DENSE; }
};
