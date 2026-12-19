#pragma once

#include <Epub/Page.h>

#include <cstddef>
#include <cstdint>
#include <memory>
#include <string>
#include <vector>

#include "DictionaryLookup.h"
#include "activities/Activity.h"
#include "vocabulary/VocabularyStore.h"

// Word selection over the current reader page for the dictionary (or the
// offline wiki). Buttons step through words/rows; on touch boards a touch-down
// moves the highlight and a tap on a word looks it up directly.
//
// With a directQuery (text chosen in a clipping selection) the screen skips the
// picker and opens that text's definition; it finishes when the definition
// closes, isCancelled telling a long Back (to the book) from a short one.
class DictionaryWordSelectActivity final : public Activity {
 public:
  DictionaryWordSelectActivity(GfxRenderer& renderer, MappedInputManager& mappedInput, std::shared_ptr<Page> page,
                               int readerFontId, int marginLeft, int marginTop, bool isWikiLookup = false,
                               std::string directQuery = {}, VocabularyContext vocabulary = {})
      : Activity("DictionaryWordSelect", renderer, mappedInput),
        page(std::move(page)),
        readerFontId(readerFontId),
        marginLeft(marginLeft),
        marginTop(marginTop),
        isWikiLookup_(isWikiLookup),
        directLookup(!directQuery.empty()),
        directQuery(std::move(directQuery)),
        vocabulary(std::move(vocabulary)) {}

  void onEnter() override;
  void onExit() override;
  void loop() override;
  void render(RenderLock&&) override;
  bool isReaderActivity() const override { return true; }

 private:
  struct WordInfo {
    std::string text;
    std::string lookupText;
    int16_t screenX = 0;
    int16_t screenY = 0;
    int16_t width = 0;
    int16_t row = 0;
    int continuationIndex = -1;
    int continuationOf = -1;
  };

  struct Row {
    int16_t y = 0;
    std::vector<int> wordIndices;
  };

  struct SelectionRect {
    int x = 0;
    int y = 0;
    int width = 0;
    int height = 0;
  };

  struct SelectionRegionCache {
    SelectionRect rect;
    uint8_t* buffer = nullptr;
    size_t capacity = 0;
    size_t size = 0;
    bool stored = false;
  };

  static constexpr size_t MAX_SELECTION_REGIONS = 2;

  std::shared_ptr<Page> page;
  int readerFontId = 0;
  int marginLeft = 0;
  int marginTop = 0;
  std::vector<WordInfo> words;
  std::vector<Row> rows;
  int currentRow = 0;
  int currentWordInRow = 0;
  bool isWikiLookup_ = false;
  bool directLookup = false;
  std::string directQuery;
  // Where the lookup happened, for the vocabulary export (VocabularyStore).
  VocabularyContext vocabulary;
  // Stays open while a definition screen this opened is up (lookups from inside it).
  DictionaryLookup dictionary;  // Offline Wikipedia: selected word opens the wiki search
  SelectionRegionCache selectionRegions[MAX_SELECTION_REGIONS];
  size_t selectionRegionCount = 0;

  void extractWords();
  void prepareReaderFontMetrics();
  int measureWordWidth(const char* text) const;
  void mergeHyphenatedWords();
  void moveRow(int delta);
  void moveWord(int delta);
  // Touch helpers (upstream): word under a touch point (finger slop included),
  // -1 when none; and moving the cursor straight to a word index.
  int wordAt(int x, int y) const;
  bool selectWordIndex(int index);
  void cancelSelection();
  void lookupSelectedWord();
  void lookUp(const std::string& query);
  void finishDirectLookupOrRepaint();
  int selectedWordIndex() const;
  void updateSelectionHighlight();
  bool redrawSelectionFast();
  void prewarmCurrentSelectionText() const;
  size_t collectSelectionRects(SelectionRect* rects, size_t maxRects) const;
  bool storeSelectionBaseRegions();
  bool restoreSelectionBaseRegions() const;
  void invalidateSelectionRegionCache();
  void freeSelectionRegionCache();
  void drawSelectionHighlight();
};
