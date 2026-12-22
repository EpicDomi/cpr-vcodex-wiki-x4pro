#pragma once

#include <Txt.h>

#include <atomic>
#include <memory>
#include <string>
#include <vector>

#include "CrossPointSettings.h"
#include "EndOfBookOptions.h"
#include "activities/Activity.h"

class TxtReaderActivity final : public Activity {
 public:
  struct TextLine {
    struct TextSpan {
      std::string text;
      uint8_t style = 0;
    };

    std::string text;
    std::vector<TextSpan> spans;
    uint8_t style = 0;
    uint8_t alignment = CrossPointSettings::LEFT_ALIGN;
    uint8_t indent = 0;
  };

 private:
  std::unique_ptr<Txt> txt;

  int currentPage = 0;
  int totalPages = 1;
  int pagesUntilFullRefresh = 0;

  // Streaming text reader - stores file offsets for each page
  std::vector<uint32_t> pageOffsets;  // File offset for start of each page
  // Markdown only: characters of the first line, as displayed, that the page before already showed.
  std::vector<uint16_t> pageSkips;
  std::vector<TextLine> currentPageLines;
  int linesPerPage = 0;
  int viewportWidth = 0;
  bool initialized = false;
  bool statusBarTemporarilyHidden = false;
  std::string stableBookId;
  bool pendingForceFullRefresh = false;
  bool waitingForConfirmSecondClick = false;
  unsigned long firstConfirmClickMs = 0UL;

  // End-of-book next-book suggestions (upstream). Built lazily on the render
  // task; the ready flag is the release/acquire publication point for loop().
  std::unique_ptr<EndOfBookOptions> endOfBookOptions;
  std::atomic<bool> endOfBookOptionsReady{false};

  // Cached settings for cache validation (different fonts/margins require re-indexing)
  int cachedFontId = 0;
  uint8_t cachedScreenMargin = 0;
  uint8_t cachedParagraphAlignment = CrossPointSettings::LEFT_ALIGN;
  int cachedOrientedMarginTop = 0;
  int cachedOrientedMarginRight = 0;
  int cachedOrientedMarginBottom = 0;
  int cachedOrientedMarginLeft = 0;

  void renderPage();
  void renderStatusBar() const;
  void renderEndOfBook();

  void initializeReader();
  struct PageStart {
    uint32_t offset = 0;
    uint16_t skip = 0;
    bool operator<(const PageStart& other) const {
      return offset != other.offset ? offset < other.offset : skip < other.skip;
    }
  };
  PageStart pageStart(const int page) const {
    return {pageOffsets[page], pageSkips.empty() ? uint16_t{0} : pageSkips[page]};
  }
  void addPage(const PageStart& start);
  // The last page that starts at or before `position`.
  int pageAt(const PageStart& position) const;
  size_t fittingLength(const TextLine& line, size_t start, int maxWidth) const;
  bool loadPageAtOffset(const PageStart& start, std::vector<TextLine>& outLines, PageStart& next);
  bool offsetInOldIndex(int page, uint32_t& offset) const;
  void buildPageIndex();
  bool loadPageIndexCache();
  void savePageIndexCache() const;
  void saveProgress() const;
  // False when the record only holds a page number and its text cannot be found.
  bool readProgress(PageStart& position, int& page);
  bool skipPages(int amount);
  bool isAtEndOfBook() const { return initialized && currentPage >= totalPages; }
  void returnFromEndOfBook();
  bool endOfBookMenuActive() const;
  bool handleEndOfBookMenu();
  void clearEndOfBookOptionsIfNeeded();
  bool handleBackNavigation();
  void requestCurrentPageFullRefresh();
  void toggleTemporaryStatusBar();
  std::string moveCompletedBookIfEnabled();
  void exitReaderAfterOptionalCompletedMove();
  void finishBookAndExit();

 public:
  explicit TxtReaderActivity(GfxRenderer& renderer, MappedInputManager& mappedInput, std::unique_ptr<Txt> txt,
                             bool allowFastInitialRefresh = false);
  void onEnter() override;
  void onExit() override;
  void loop() override;
  void render(RenderLock&&) override;
  bool isReaderActivity() const override { return true; }
  bool handleForcedRefresh() override {
    {
      RenderLock lock(*this);
      pagesUntilFullRefresh = 1;
      pendingForceFullRefresh = true;
    }
    requestUpdate();
    return true;
  }
  ScreenshotInfo getScreenshotInfo() const override;
};
