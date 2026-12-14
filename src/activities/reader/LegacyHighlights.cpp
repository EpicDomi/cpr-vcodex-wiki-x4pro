#include "LegacyHighlights.h"

#include <Epub.h>
#include <Epub/Page.h>
#include <Epub/Section.h>
#include <Epub/blocks/TextBlock.h>
#include <Logging.h>

#include <algorithm>
#include <cstdlib>
#include <memory>
#include <optional>
#include <string>
#include <vector>

#include "BookmarkStore.h"
#include "ClippingStore.h"
#include "HighlightTextMatcher.h"
#include "clippings/ClippingsManager.h"

namespace {

// How far (in pages) a converted highlight may be found from its recorded page.
// The visible-text offset is layout independent, so one page either side covers
// rounding; a highlight saved without one falls back to its old page number,
// which a different font size moves further.
constexpr int OFFSET_HINT_RADIUS = 1;
constexpr int PAGE_HINT_RADIUS = 3;

struct WordRef {
  const TextBlock* block = nullptr;
  uint16_t index = 0;
};

bool hasEmSpacePrefix(const char* text) {
  return text && static_cast<unsigned char>(text[0]) == 0xE2 && static_cast<unsigned char>(text[1]) == 0x80 &&
         static_cast<unsigned char>(text[2]) == 0x83;
}

bool visible(const char* raw) {
  if (!raw) return false;
  for (const char* cursor = raw + (hasEmSpacePrefix(raw) ? 3 : 0); *cursor; ++cursor) {
    if (*cursor != ' ' && *cursor != '\t' && *cursor != '\r' && *cursor != '\n') return true;
  }
  return false;
}

// The visible words of one or two pages, in layout order.
void collectWords(const Page* page, std::vector<WordRef>& out) {
  if (!page) return;
  for (const auto& element : page->elements) {
    if (!element || element->getTag() != TAG_PageLine) continue;
    const auto* block = static_cast<const PageLine&>(*element).getBlock();
    if (!block) continue;
    for (uint16_t i = 0; i < block->wordCount(); ++i) {
      if (visible(block->wordText(i))) out.push_back({block, i});
    }
  }
}

}  // namespace

namespace legacyHighlights {

size_t migrate(BookmarkStore& bookmarks, Epub& epub) {
  std::vector<BookmarkStore::Bookmark> moved;
  for (const auto& item : bookmarks.getAll()) {
    if (!item.isTextHighlight || item.snippet.empty()) continue;
    std::string chapterTitle;
    const int tocIndex = epub.getTocIndexForSpineIndex(item.spineIndex);
    if (tocIndex >= 0) chapterTitle = epub.getTocItem(tocIndex).title;
    const uint32_t pageOffset = item.hasVisibleTextOffset ? item.visibleTextOffset : UINT32_MAX;
    const auto result =
        CLIPPINGS.addClipping(item.spineIndex, item.pageNumber, std::max(item.pageNumber, item.endPageNumber), 1,
                              static_cast<uint16_t>(pageOffset & 0xFFFF), static_cast<uint16_t>(pageOffset >> 16), 0,
                              chapterTitle.c_str(), UINT16_MAX, item.snippet, 0, UINT32_MAX, UINT32_MAX);
    if (result != ClippingStore::AddResult::Added) {
      LOG_ERR("CLIP", "Could not convert a highlight in %s", epub.getPath().c_str());
      continue;
    }
    ClippingsManager::saveClipping(epub.getTitle(), epub.getAuthor(), chapterTitle, item.pageNumber + 1, item.snippet);
    moved.push_back(item);
  }
  for (const auto& item : moved) bookmarks.removeItem(item);
  if (!moved.empty()) {
    bookmarks.save();
    LOG_INF("CLIP", "Converted %u highlights to clippings", static_cast<unsigned>(moved.size()));
  }
  return moved.size();
}

bool anchorOnPage(Section& section, const int spineIndex, const Page& page) {
  const int currentPage = section.currentPage;
  std::vector<WordRef> words;
  size_t firstPageWords = 0;
  bool wordsLoaded = false;
  std::unique_ptr<Page> nextPage;
  bool anchored = false;
  std::string text;

  for (size_t index = 0; index < CLIPPINGS.clippingCount(); ++index) {
    const Clipping* clipping = CLIPPINGS.clippingAt(index);
    if (!clipping || clipping->spineIndex != spineIndex || !clippingIsUnanchoredLegacy(*clipping)) continue;

    const uint32_t pageOffset = clippingLegacyPageOffset(*clipping);
    std::optional<uint16_t> hint;
    if (pageOffset != UINT32_MAX) hint = section.getPageForVisibleTextOffset(pageOffset);
    const int radius = hint ? OFFSET_HINT_RADIUS : PAGE_HINT_RADIUS;
    const int hintPage = hint ? static_cast<int>(*hint) : static_cast<int>(clipping->startPage);
    if (std::abs(currentPage - hintPage) > radius) continue;

    if (!CLIPPINGS.readClippingText(index, text) || text.empty()) continue;
    if (!wordsLoaded) {
      wordsLoaded = true;
      if (currentPage + 1 < section.pageCount) nextPage = section.loadPage(currentPage + 1);
      collectWords(&page, words);
      firstPageWords = words.size();
      collectWords(nextPage.get(), words);
    }
    if (firstPageWords == 0) break;

    const auto getWord = [&](const size_t word) {
      const auto& ref = words[word];
      const char* raw = ref.block->wordText(ref.index);
      return HighlightTextMatcher::Word{raw + (hasEmSpacePrefix(raw) ? 3 : 0),
                                        ref.block->wordHasDiscretionaryHyphen(ref.index)};
    };
    const auto match = HighlightTextMatcher::findUnique(text.c_str(), words.size(), getWord, firstPageWords);
    if (!match.found || match.ambiguous || match.end >= words.size()) continue;
    const auto start = words[match.start].block->wordSourceRange(words[match.start].index);
    const auto end = words[match.end].block->wordSourceRange(words[match.end].index);
    if (start.start == UINT32_MAX || end.end == UINT32_MAX || start.start > end.end) continue;
    if (CLIPPINGS.anchorClipping(index, start.start, end.end)) {
      anchored = true;
      LOG_DBG("CLIP", "Anchored converted highlight %u on page %d", static_cast<unsigned>(index), currentPage);
    }
  }
  return anchored;
}

}  // namespace legacyHighlights
