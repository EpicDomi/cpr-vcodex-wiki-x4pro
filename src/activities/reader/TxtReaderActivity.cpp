#include "TxtReaderActivity.h"

#include <BidiUtils.h>
#include <FontCacheManager.h>
#include <FsHelpers.h>
#include <GfxRenderer.h>
#include <HalStorage.h>
#include <I18n.h>
#include <Memory.h>
#include <Serialization.h>
#include <Utf8.h>

#include <algorithm>
#include <cctype>
#include <cstring>

#include "AchievementsStore.h"
#include "CrossPointSettings.h"
#include "CrossPointState.h"
#include "MappedInputManager.h"
#include "ProgressFile.h"
#include "ReaderUtils.h"
#include "ReadingStatsStore.h"
#include "RecentBooksStore.h"
#include "SdCardFontGlobals.h"
#include "activities/apps/ReadingStatsDetailActivity.h"
#include "components/UITheme.h"
#include "fontIds.h"
#include "util/AchievementPopupUtils.h"
#include "util/BookIdentity.h"
#include "util/CompletedBookMover.h"

namespace {
constexpr size_t CHUNK_SIZE = 8 * 1024;  // 8KB chunk for reading
// Cache file magic and version
constexpr uint32_t CACHE_MAGIC = 0x54585449;  // "TXTI"
constexpr uint8_t CACHE_VERSION = 5;          // Increment when cache format changes
// Version 4 had the same header; its page offsets are still used once, to find the saved page's text.
constexpr uint8_t OLD_CACHE_VERSION = 4;
constexpr size_t CACHE_HEADER_SIZE = 30;
constexpr uint8_t MARKDOWN_QUOTE_INDENT = 1;
constexpr uint8_t MARKDOWN_LIST_INDENT = 1;

std::string getStableProgressPath(const std::string& bookId) {
  return BookIdentity::getStableDataFilePath(bookId, "txt_progress.bin");
}

std::string getLegacyProgressPath(Txt& txt) { return txt.getCachePath() + "/progress.bin"; }

void exitReaderToHomeOrStats(GfxRenderer& renderer, MappedInputManager& mappedInput, const std::string& bookPath) {
  READING_STATS.endSession();
  ACHIEVEMENTS.recordSessionEnded(READING_STATS.getLastSessionSnapshot());
  showPendingAchievementPopups(renderer);
  const bool countedSession = READING_STATS.getLastSessionSnapshot().valid &&
                              READING_STATS.getLastSessionSnapshot().counted &&
                              READING_STATS.getLastSessionSnapshot().path == bookPath;

  if (SETTINGS.showStatsAfterReading && countedSession && !bookPath.empty()) {
    activityManager.replaceActivity(
        std::make_unique<ReadingStatsDetailActivity>(renderer, mappedInput, bookPath, ReadingStatsDetailContext{true}));
  } else {
    activityManager.goHome();
  }
}

bool startsWithAt(const std::string& text, const size_t pos, const char* marker) {
  const size_t markerLen = strlen(marker);
  return pos + markerLen <= text.length() && text.compare(pos, markerLen, marker) == 0;
}

std::string trimMarkdownWhitespace(const std::string& text) {
  size_t begin = 0;
  while (begin < text.length() && std::isspace(static_cast<unsigned char>(text[begin]))) {
    begin++;
  }
  size_t end = text.length();
  while (end > begin && std::isspace(static_cast<unsigned char>(text[end - 1]))) {
    end--;
  }
  return text.substr(begin, end - begin);
}

EpdFontFamily::Style combineMarkdownStyle(const EpdFontFamily::Style baseStyle, const bool bold, const bool italic) {
  uint8_t style = static_cast<uint8_t>(baseStyle);
  if (bold) {
    style |= EpdFontFamily::BOLD;
  }
  if (italic) {
    style |= EpdFontFamily::ITALIC;
  }
  return static_cast<EpdFontFamily::Style>(style & EpdFontFamily::BOLD_ITALIC);
}

void appendMarkdownSpan(TxtReaderActivity::TextLine& line, const std::string& text, const EpdFontFamily::Style style) {
  if (text.empty()) {
    return;
  }
  line.text += text;
  const uint8_t rawStyle = static_cast<uint8_t>(style);
  if (!line.spans.empty() && line.spans.back().style == rawStyle) {
    line.spans.back().text += text;
    return;
  }
  line.spans.push_back({text, rawStyle});
}

void parseMarkdownInlineSpans(TxtReaderActivity::TextLine& line, const std::string& text,
                              const EpdFontFamily::Style baseStyle) {
  std::string buffer;
  bool bold = false;
  bool italic = false;
  bool code = false;

  const auto flush = [&]() {
    appendMarkdownSpan(line, buffer, code ? baseStyle : combineMarkdownStyle(baseStyle, bold, italic));
    buffer.clear();
  };

  for (size_t i = 0; i < text.length(); ++i) {
    const char c = text[i];
    if (c == '\\' && i + 1 < text.length()) {
      buffer += text[++i];
      continue;
    }

    if (c == '`') {
      flush();
      code = !code;
      continue;
    }

    if (!code && c == '!' && i + 1 < text.length() && text[i + 1] == '[') {
      i++;
      continue;
    }

    if (!code && text[i] == '[') {
      const size_t labelEnd = text.find(']', i + 1);
      if (labelEnd != std::string::npos && labelEnd + 1 < text.length() && text[labelEnd + 1] == '(') {
        const size_t urlEnd = text.find(')', labelEnd + 2);
        if (urlEnd != std::string::npos) {
          flush();
          parseMarkdownInlineSpans(line, text.substr(i + 1, labelEnd - i - 1),
                                   combineMarkdownStyle(baseStyle, bold, italic));
          i = urlEnd;
          continue;
        }
      }
    }

    if (!code && (c == '*' || c == '_')) {
      const bool triple = i + 2 < text.length() && text[i + 1] == c && text[i + 2] == c;
      const bool doubleMarker = i + 1 < text.length() && text[i + 1] == c;
      if (triple || doubleMarker) {
        flush();
        if (triple) {
          bold = !bold;
          italic = !italic;
          i += 2;
        } else {
          bold = !bold;
          i++;
        }
        continue;
      }
      const auto isSpace = [&](const size_t at) { return at >= text.length() || text[at] == ' ' || text[at] == '\t'; };
      const auto isWord = [&](const size_t at) {
        return at < text.length() &&
               (std::isalnum(static_cast<unsigned char>(text[at])) || static_cast<unsigned char>(text[at]) >= 0x80);
      };
      const bool afterSpace = i == 0 || isSpace(i - 1);
      // An underscore inside a word, as in a file name, is only a letter.
      const bool insideWord = c == '_' && i > 0 && isWord(i - 1) && isWord(i + 1);
      const bool closes = italic && !afterSpace;
      const bool opens = !italic && !isSpace(i + 1) && text.find(c, i + 1) != std::string::npos;
      if (!insideWord && (closes || opens)) {
        flush();
        italic = !italic;
        continue;
      }
    }

    buffer += c;
  }

  flush();
}

TxtReaderActivity::TextLine makePlainTextLine(const std::string& text,
                                              const uint8_t alignment = CrossPointSettings::LEFT_ALIGN) {
  TxtReaderActivity::TextLine line;
  line.text = text;
  line.alignment = alignment;
  if (!text.empty()) {
    line.spans.push_back({text, line.style});
  }
  return line;
}

TxtReaderActivity::TextLine parseMarkdownLine(const std::string& rawLine,
                                              const uint8_t fallbackAlignment = CrossPointSettings::LEFT_ALIGN) {
  TxtReaderActivity::TextLine line;
  line.alignment = fallbackAlignment;

  std::string text = rawLine;
  size_t pos = 0;
  while (pos < text.length() && pos < 3 && text[pos] == ' ') {
    pos++;
  }
  text = text.substr(pos);

  if (text.empty()) {
    return line;
  }

  int headerLevel = 0;
  while (headerLevel < 6 && headerLevel < static_cast<int>(text.length()) && text[headerLevel] == '#') {
    headerLevel++;
  }
  if (headerLevel > 0 && headerLevel < static_cast<int>(text.length()) &&
      std::isspace(static_cast<unsigned char>(text[headerLevel]))) {
    line.style = EpdFontFamily::BOLD;
    line.alignment = CrossPointSettings::CENTER_ALIGN;
    parseMarkdownInlineSpans(line, trimMarkdownWhitespace(text.substr(headerLevel + 1)), EpdFontFamily::BOLD);
    return line;
  }

  if (startsWithAt(text, 0, ">")) {
    size_t quotePos = 1;
    if (quotePos < text.length() && text[quotePos] == ' ') {
      quotePos++;
    }
    line.style = EpdFontFamily::ITALIC;
    line.indent = MARKDOWN_QUOTE_INDENT;
    parseMarkdownInlineSpans(line, trimMarkdownWhitespace(text.substr(quotePos)), EpdFontFamily::ITALIC);
    return line;
  }

  if ((startsWithAt(text, 0, "- ") || startsWithAt(text, 0, "* ") || startsWithAt(text, 0, "+ "))) {
    line.indent = MARKDOWN_LIST_INDENT;
    appendMarkdownSpan(line, "- ", EpdFontFamily::REGULAR);
    parseMarkdownInlineSpans(line, trimMarkdownWhitespace(text.substr(2)), EpdFontFamily::REGULAR);
    return line;
  }

  size_t numberPos = 0;
  while (numberPos < text.length() && std::isdigit(static_cast<unsigned char>(text[numberPos]))) {
    numberPos++;
  }
  if (numberPos > 0 && numberPos + 1 < text.length() && text[numberPos] == '.' && text[numberPos + 1] == ' ') {
    line.indent = MARKDOWN_LIST_INDENT;
    appendMarkdownSpan(line, text.substr(0, numberPos + 2), EpdFontFamily::REGULAR);
    parseMarkdownInlineSpans(line, trimMarkdownWhitespace(text.substr(numberPos + 2)), EpdFontFamily::REGULAR);
    return line;
  }

  if ((startsWithAt(text, 0, "```") || startsWithAt(text, 0, "~~~"))) {
    line.text.clear();
    return line;
  }

  parseMarkdownInlineSpans(line, text, EpdFontFamily::REGULAR);
  return line;
}

int getTextLineWidth(GfxRenderer& renderer, const int fontId, const TxtReaderActivity::TextLine& line) {
  if (line.spans.empty()) {
    return renderer.getTextAdvanceX(fontId, line.text.c_str(), static_cast<EpdFontFamily::Style>(line.style));
  }
  int width = 0;
  for (const auto& span : line.spans) {
    width += renderer.getTextAdvanceX(fontId, span.text.c_str(), static_cast<EpdFontFamily::Style>(span.style));
  }
  return width;
}

TxtReaderActivity::TextLine sliceTextLine(const TxtReaderActivity::TextLine& source, const size_t begin,
                                          const size_t length) {
  TxtReaderActivity::TextLine out;
  out.style = source.style;
  out.alignment = source.alignment;
  out.indent = source.indent;

  const size_t end = begin + length;
  size_t spanBegin = 0;
  for (const auto& span : source.spans) {
    const size_t spanEnd = spanBegin + span.text.length();
    if (spanEnd > begin && spanBegin < end) {
      const size_t localBegin = begin > spanBegin ? begin - spanBegin : 0;
      const size_t localEnd = std::min(span.text.length(), end - spanBegin);
      std::string part = span.text.substr(localBegin, localEnd - localBegin);
      out.text += part;
      out.spans.push_back({std::move(part), span.style});
    }
    spanBegin = spanEnd;
  }

  if (out.spans.empty() && !source.text.empty()) {
    out.text = source.text.substr(begin, length);
    out.spans.push_back({out.text, source.style});
  }

  return out;
}
}  // namespace

TxtReaderActivity::TxtReaderActivity(GfxRenderer& renderer, MappedInputManager& mappedInput, std::unique_ptr<Txt> txt,
                                     const bool allowFastInitialRefresh)
    : Activity("TxtReader", renderer, mappedInput), txt(std::move(txt)) {
  if (allowFastInitialRefresh) {
    // Upstream: boot -> last book handoff may skip the first clean refresh.
    const int refreshFrequency = SETTINGS.getRefreshFrequency();
    pagesUntilFullRefresh = refreshFrequency > 1 ? refreshFrequency : 2;
  }
}

void TxtReaderActivity::onEnter() {
  Activity::onEnter();

  if (!txt) {
    return;
  }

  ensureSdFontLoaded();

  ReaderUtils::applyOrientation(renderer, SETTINGS.orientation);

  txt->setupCacheDir();

  // Save current txt as last opened file and add to recent books
  auto filePath = txt->getPath();
  auto fileName = filePath.substr(filePath.rfind('/') + 1);
  stableBookId = BookIdentity::resolveStableBookId(filePath);
  APP_STATE.openEpubPath = filePath;
  APP_STATE.saveToFile();
  RECENT_BOOKS.addBook(filePath, fileName, "", "", stableBookId);
  READING_STATS.beginSession(filePath, txt->getTitle(), "", txt->getCoverBmpPath(), 0, "", 0);

  // Trigger first update
  requestUpdate();
}

void TxtReaderActivity::onExit() {
  Activity::onExit();

  ReaderUtils::requestReaderUiTransitionRefresh(renderer);

  // Reset orientation back to portrait for the rest of the UI
  renderer.setOrientation(GfxRenderer::Orientation::Portrait);

  APP_STATE.readerActivityLoadCount = 0;
  READING_STATS.endSession();
  ACHIEVEMENTS.recordSessionEnded(READING_STATS.getLastSessionSnapshot());
  txt.reset();
  decltype(pageOffsets)().swap(pageOffsets);
  decltype(pageSkips)().swap(pageSkips);
  decltype(currentPageLines)().swap(currentPageLines);
  endOfBookOptions.reset();
  endOfBookOptionsReady.store(false, std::memory_order_release);
  APP_STATE.saveToFile();
}

bool TxtReaderActivity::endOfBookMenuActive() const {
  return isAtEndOfBook() && endOfBookOptionsReady.load(std::memory_order_acquire) && endOfBookOptions &&
         endOfBookOptions->menuActive();
}

void TxtReaderActivity::clearEndOfBookOptionsIfNeeded() {
  if (isAtEndOfBook() || !endOfBookOptionsReady.load(std::memory_order_acquire)) return;

  RenderLock lock(*this);
  endOfBookOptionsReady.store(false, std::memory_order_release);
  endOfBookOptions.reset();
}

void TxtReaderActivity::finishBookAndExit() {
  READING_STATS.noteActivity();
  READING_STATS.updateProgress(100, true, "", 100);
  exitReaderAfterOptionalCompletedMove();
}

bool TxtReaderActivity::handleEndOfBookMenu() {
  if (!endOfBookMenuActive()) {
    return false;
  }

  std::string openPath;
  switch (endOfBookOptions->handleMenuInput(mappedInput, &openPath)) {
    case EndOfBookOptions::Action::OpenBook:
      READING_STATS.updateProgress(100, true, "", 100);
      moveCompletedBookIfEnabled();
      activityManager.goToReader(openPath);
      return true;
    case EndOfBookOptions::Action::GoHome:
      finishBookAndExit();
      return true;
    case EndOfBookOptions::Action::LastPage:
      returnFromEndOfBook();
      requestUpdate();
      return true;
    case EndOfBookOptions::Action::Redraw:
      requestUpdate();
      return true;
    case EndOfBookOptions::Action::None:
      return false;
  }
  return false;
}

void TxtReaderActivity::returnFromEndOfBook() { currentPage = totalPages > 0 ? totalPages - 1 : 0; }

bool TxtReaderActivity::handleBackNavigation() {
  // No left-edge swipe-to-exit on the reading surface: in swipe page-turn
  // mode a right swipe must page back instead (see ReaderUtils::handleBackNavigation).
  if (mappedInput.wasBackGesture()) {
    return false;
  }

  const bool backTriggered =
      mappedInput.wasLongPressed(MappedInputManager::Button::Back, ReaderUtils::GO_BACK_OR_HOME_MS) ||
      mappedInput.wasReleased(MappedInputManager::Button::Back);
  if (!backTriggered) return false;

  const bool longPress = mappedInput.getHeldTime() >= ReaderUtils::GO_BACK_OR_HOME_MS;
  if (longPress != static_cast<bool>(SETTINGS.backShortToFileBrowser)) {
    // File browser, starting in the book's folder (after an optional completed-book move).
    const std::string fileBrowserPath = moveCompletedBookIfEnabled();
    READING_STATS.endSession();
    ACHIEVEMENTS.recordSessionEnded(READING_STATS.getLastSessionSnapshot());
    showPendingAchievementPopups(renderer);
    activityManager.goToFileBrowser(fileBrowserPath);
  } else {
    exitReaderAfterOptionalCompletedMove();
  }
  return true;
}

void TxtReaderActivity::loop() {
  READING_STATS.tickActiveSession();
  const unsigned long nowMs = millis();

  clearEndOfBookOptionsIfNeeded();
  if (handleEndOfBookMenu()) return;

  // Fork: edge slides adjust the frontlight (src/fork/ReaderLightControls).
  if (readerlight::handleEdgeSlide(mappedInput, renderer)) return;

  if (waitingForConfirmSecondClick && ReaderUtils::hasNonConfirmNavigationInput(mappedInput)) {
    waitingForConfirmSecondClick = false;
    firstConfirmClickMs = 0UL;
  }

  if (mappedInput.wasReleased(MappedInputManager::Button::Confirm) &&
      ReaderUtils::registerConfirmDoubleClick(waitingForConfirmSecondClick, firstConfirmClickMs, nowMs)) {
    requestCurrentPageFullRefresh();
    return;
  }

  if (ReaderUtils::shouldToggleStatusBar(mappedInput)) {
    toggleTemporaryStatusBar();
    return;
  }

  if (handleBackNavigation()) return;

  const auto touch = ReaderUtils::detectTouchPageTurn(renderer, mappedInput, false, -1, /*reserveReaderMenuTap=*/false);
  auto [prevTriggered, nextTriggered, fromTilt] = ReaderUtils::detectPageTurn(mappedInput);
  prevTriggered = prevTriggered || touch.prev;
  nextTriggered = nextTriggered || touch.next;
  if (!prevTriggered && !nextTriggered) {
    return;
  }
  if (fromTilt) {
    waitingForConfirmSecondClick = false;
    firstConfirmClickMs = 0UL;
  }

  if (isAtEndOfBook()) {
    // The suggestion menu (when shown) already consumed its input above.
    if (endOfBookMenuActive()) return;
    if (nextTriggered) {
      finishBookAndExit();
    } else {
      returnFromEndOfBook();
      requestUpdate();
    }
    return;
  }

  const unsigned long heldMs = (touch.prev || touch.next) ? touch.heldMs : mappedInput.getHeldTime();
  const bool skip = !fromTilt && SETTINGS.longPressButtonBehavior == CrossPointSettings::LONG_PRESS_CHAPTER_SKIP &&
                    heldMs >= ReaderUtils::SKIP_HOLD_MS;
  const int amount = skip ? 10 : 1;
  RenderLock turnLock(*this);

  if (prevTriggered) {
    if (skipPages(-amount)) {
      READING_STATS.noteActivity();
      requestUpdate();
    }
  } else if (nextTriggered) {
    if (skipPages(amount)) {
      READING_STATS.noteActivity();
      requestUpdate();
    }
  }
}

bool TxtReaderActivity::skipPages(const int amount) {
  if (!initialized) return false;

  int newPage = currentPage + amount;
  if (newPage < 0) newPage = 0;
  // totalPages is an intentional end-of-book sentinel. Keep it reachable so
  // multi-page skips and ordinary forward turns share the same completion path.
  if (newPage > totalPages) newPage = totalPages;
  if (newPage == currentPage) return false;

  currentPage = newPage;
  return true;
}

void TxtReaderActivity::requestCurrentPageFullRefresh() {
  READING_STATS.noteActivity();
  pendingForceFullRefresh = true;
  requestUpdate();
}

void TxtReaderActivity::toggleTemporaryStatusBar() {
  READING_STATS.noteActivity();
  {
    RenderLock lock(*this);
    statusBarTemporarilyHidden = !statusBarTemporarilyHidden;
    initialized = false;
    pageOffsets.clear();
    pageSkips.clear();
    currentPageLines.clear();
    pendingForceFullRefresh = true;
  }
  requestUpdate();
}

std::string TxtReaderActivity::moveCompletedBookIfEnabled() {
  if (!txt) {
    return "";
  }

  const std::string sourcePath = txt->getPath();
  if (!SETTINGS.moveCompletedBooks) {
    return sourcePath;
  }

  const auto* statsBook = READING_STATS.findBook(!stableBookId.empty() ? stableBookId : sourcePath);
  if (!statsBook || !statsBook->completed) {
    return sourcePath;
  }

  const std::string title = txt->getTitle();
  const std::string coverBmpPath = txt->getCoverBmpPath();
  {
    RenderLock lock(*this);
    txt.reset();
  }

  const auto moveResult =
      CompletedBookMover::moveCompletedBookIfEnabled(sourcePath, title, "", coverBmpPath, stableBookId);
  return moveResult.moved ? moveResult.destinationPath : sourcePath;
}

void TxtReaderActivity::exitReaderAfterOptionalCompletedMove() {
  const std::string exitPath = moveCompletedBookIfEnabled();
  exitReaderToHomeOrStats(renderer, mappedInput, exitPath);
}

void TxtReaderActivity::initializeReader() {
  if (initialized) {
    return;
  }

  // Store current settings for cache validation
  cachedFontId = SETTINGS.getReaderFontId();
  cachedScreenMargin = SETTINGS.screenMargin;
  cachedParagraphAlignment = SETTINGS.paragraphAlignment;

  // Calculate viewport dimensions
  renderer.getOrientedViewableTRBL(&cachedOrientedMarginTop, &cachedOrientedMarginRight, &cachedOrientedMarginBottom,
                                   &cachedOrientedMarginLeft);
  cachedOrientedMarginTop += cachedScreenMargin;
  cachedOrientedMarginLeft += cachedScreenMargin;
  cachedOrientedMarginRight += cachedScreenMargin;
  const uint8_t statusBarHeight = statusBarTemporarilyHidden ? 0 : UITheme::getInstance().getStatusBarHeight();
  cachedOrientedMarginBottom += std::max(cachedScreenMargin, statusBarHeight);

  viewportWidth = renderer.getScreenWidth() - cachedOrientedMarginLeft - cachedOrientedMarginRight;
  const int viewportHeight = renderer.getScreenHeight() - cachedOrientedMarginTop - cachedOrientedMarginBottom;
  const int lineHeight = renderer.getLineHeight(cachedFontId);

  linesPerPage = viewportHeight / lineHeight;
  if (linesPerPage < 1) linesPerPage = 1;

  LOG_DBG("TRS", "Viewport: %dx%d, lines per page: %d", viewportWidth, viewportHeight, linesPerPage);

  // First: building a new index replaces the old one, which a saved page number may refer to.
  PageStart savedPosition;
  int savedPage = 0;
  const bool hasSavedPosition = readProgress(savedPosition, savedPage);

  if (!loadPageIndexCache()) {
    buildPageIndex();
    savePageIndexCache();
  }

  currentPage = hasSavedPosition ? pageAt(savedPosition) : std::max(0, std::min(savedPage, totalPages - 1));

  initialized = true;
}

void TxtReaderActivity::buildPageIndex() {
  pageOffsets.clear();
  pageSkips.clear();
  PageStart start;
  addPage(start);

  const size_t fileSize = txt->getFileSize();

  LOG_DBG("TRS", "Building page index for %zu bytes...", fileSize);

  GUI.drawPopup(renderer, tr(STR_INDEXING));
  // The popup is a full render of its own; do not fast-refresh over it.
  pagesUntilFullRefresh = 1;

  std::vector<TextLine> tempLines;
  while (start.offset < fileSize) {
    PageStart next = start;
    if (!loadPageAtOffset(start, tempLines, next)) {
      break;
    }

    if (!(start < next)) {
      // No progress made, avoid infinite loop
      break;
    }

    start = next;
    if (start.offset < fileSize) {
      addPage(start);
    }

    // Yield to other tasks periodically
    if (pageOffsets.size() % 20 == 0) {
      vTaskDelay(1);
    }
  }

  totalPages = pageOffsets.size();
  LOG_DBG("TRS", "Built page index: %d pages", totalPages);
}

void TxtReaderActivity::addPage(const PageStart& start) {
  pageOffsets.push_back(start.offset);
  if (txt->isMarkdown()) pageSkips.push_back(start.skip);
}

int TxtReaderActivity::pageAt(const PageStart& position) const {
  int low = 0;
  int high = static_cast<int>(pageOffsets.size());
  while (high - low > 1) {
    const int middle = low + (high - low) / 2;
    if (position < pageStart(middle)) {
      high = middle;
    } else {
      low = middle;
    }
  }
  return low;
}

// How many bytes of `line` from `start` fit in `maxWidth`: up to a space where there is one,
// else as many whole characters as fit, and never none.
size_t TxtReaderActivity::fittingLength(const TextLine& line, const size_t start, const int maxWidth) const {
  const std::string& text = line.text;
  const size_t remaining = text.length() - start;
  const auto fits = [&](const size_t length) {
    return getTextLineWidth(renderer, cachedFontId, sliceTextLine(line, start, length)) <= maxWidth;
  };
  const auto characterStart = [&](size_t length) {
    // At most three bytes back: text in another encoding may have no character starts at all.
    for (int i = 0; i < 3 && length > 0 && length < remaining && (text[start + length] & 0xC0) == 0x80; ++i) --length;
    return length;
  };

  // Double the length until it is too wide, then halve the difference: a long
  // paragraph is measured a few times instead of once per word.
  size_t fitting = 0;
  size_t tooLong = characterStart(std::min<size_t>(64, remaining));
  while (fits(tooLong)) {
    if (tooLong == remaining) return remaining;
    fitting = tooLong;
    tooLong = characterStart(std::min(tooLong * 2, remaining));
  }
  while (true) {
    const size_t middle = characterStart(fitting + (tooLong - fitting) / 2);
    if (middle <= fitting) break;
    if (fits(middle)) {
      fitting = middle;
    } else {
      tooLong = middle;
    }
  }
  // characterStart() steps back, so whole characters may remain between the two.
  for (size_t next = fitting + 1; next < tooLong; ++next) {
    if ((text[start + next] & 0xC0) == 0x80) continue;
    if (!fits(next)) break;
    fitting = next;
  }

  if (fitting == 0) {
    size_t length = 1;
    while (length < remaining && (text[start + length] & 0xC0) == 0x80) ++length;
    return length;
  }
  if (text[start + fitting] == ' ') return fitting;
  const size_t space = text.rfind(' ', start + fitting - 1);
  return space != std::string::npos && space > start ? space - start : fitting;
}

bool TxtReaderActivity::loadPageAtOffset(const PageStart& start, std::vector<TextLine>& outLines, PageStart& next) {
  outLines.clear();
  const size_t offset = start.offset;
  const size_t fileSize = txt->getFileSize();

  if (offset >= fileSize) {
    return false;
  }

  // Read a chunk from file
  const size_t chunkSize = std::min(CHUNK_SIZE, fileSize - offset);
  const auto buffer = makeUniqueNoThrow<uint8_t[]>(chunkSize + 1);
  if (!buffer) {
    LOG_ERR("TRS", "Failed to allocate %zu bytes", chunkSize);
    return false;
  }

  if (!txt->readContent(buffer.get(), offset, chunkSize)) {
    return false;
  }
  buffer[chunkSize] = '\0';

  // SD-card fonts need advance metrics before wrapping text. Prime them once
  // per chunk so TXT/Markdown readers do not thrash the small overflow glyph cache.
  if (renderer.isSdCardFont(cachedFontId)) {
    renderer.ensureSdCardFontReady(cachedFontId, reinterpret_cast<const char*>(buffer.get()), /*styleMask=*/0x0F);
  }

  const bool markdown = txt->isMarkdown();
  const auto pageFull = [&] { return static_cast<int>(outLines.size()) >= linesPerPage; };
  size_t skip = start.skip;
  size_t pos = offset == 0 && chunkSize >= 3 && memcmp(buffer.get(), "\xEF\xBB\xBF", 3) == 0 ? 3 : 0;  // UTF-8 mark
  next.skip = 0;

  while (pos < chunkSize && !pageFull()) {
    // Find end of line
    size_t lineEnd = pos;
    while (lineEnd < chunkSize && buffer[lineEnd] != '\n') {
      lineEnd++;
    }

    // Check if we have a complete line
    const bool lineComplete = (lineEnd < chunkSize) || (offset + lineEnd >= fileSize);
    if (!lineComplete && !outLines.empty()) {
      // Incomplete line and we already have some lines, stop here
      break;
    }
    const size_t afterLine = lineComplete ? lineEnd + 1 : lineEnd;

    // Display length: without the newline or a carriage return before it
    size_t displayLen = lineEnd - pos;
    if (displayLen > 0 && buffer[lineEnd - 1] == '\r') --displayLen;

    const std::string sourceLine(reinterpret_cast<const char*>(buffer.get() + pos), displayLen);
    if (trimMarkdownWhitespace(sourceLine).empty()) {
      // Blank lines separate paragraphs: show one for each run, and none at the top of a page.
      if (!outLines.empty() && !outLines.back().text.empty()) outLines.emplace_back();
      pos = afterLine;
      continue;
    }

    const TextLine lineInfo = markdown ? parseMarkdownLine(sourceLine, cachedParagraphAlignment)
                                       : makePlainTextLine(sourceLine, cachedParagraphAlignment);
    const int indentPx =
        lineInfo.indent * 2 * renderer.getSpaceWidth(cachedFontId, static_cast<EpdFontFamily::Style>(lineInfo.style));
    const int lineViewportWidth = std::max(1, viewportWidth - indentPx);
    size_t shown = std::min(skip, lineInfo.text.length());
    skip = 0;
    while (shown < lineInfo.text.length() && !pageFull()) {
      const size_t length = fittingLength(lineInfo, shown, lineViewportWidth);
      outLines.push_back(sliceTextLine(lineInfo, shown, length));
      shown += length;
      // Skip space at break point
      if (shown < lineInfo.text.length() && lineInfo.text[shown] == ' ') ++shown;
    }

    if (shown < lineInfo.text.length()) {
      // The page is full in the middle of this line. Markdown has to be read from the start of the
      // line again for its style, and what is displayed is shorter than the source.
      if (markdown) {
        next.skip = static_cast<uint16_t>(shown);
      } else {
        pos += shown;
      }
      break;
    }
    pos = afterLine;
  }

  // Blank lines after a full page are not worth a page of their own.
  if (next.skip == 0) {
    while (pos < chunkSize && (buffer[pos] == '\n' || buffer[pos] == '\r')) ++pos;
  }

  next.offset = static_cast<uint32_t>(std::min(offset + pos, fileSize));
  return start < next;
}

void TxtReaderActivity::renderEndOfBook() {
  if (!endOfBookOptions) {
    endOfBookOptions = makeUniqueNoThrow<EndOfBookOptions>(renderer);
    if (!endOfBookOptions) LOG_ERR("TRS", "OOM: EndOfBookOptions");
  }
  renderer.clearScreen();
  if (endOfBookOptions) {
    endOfBookOptions->loadOnce(txt->getPath());
    // Release-publish AFTER loadOnce() so the main task's acquire load can't
    // observe an object whose names/selector are still being populated.
    endOfBookOptionsReady.store(true, std::memory_order_release);
    endOfBookOptions->render(renderer, mappedInput);
  } else {
    renderer.drawCenteredText(UI_12_FONT_ID, renderer.getScreenHeight() * 3 / 8, tr(STR_END_OF_BOOK), true,
                              EpdFontFamily::BOLD);
  }
  renderer.displayBuffer();
}

void TxtReaderActivity::render(RenderLock&&) {
  if (!txt) {
    return;
  }

  // Initialize reader if not done
  if (!initialized) {
    initializeReader();
  }

  if (pageOffsets.empty()) {
    renderer.clearScreen();
    renderer.drawCenteredText(UI_12_FONT_ID, renderer.getScreenHeight() * 3 / 8, tr(STR_EMPTY_FILE), true,
                              EpdFontFamily::BOLD);
    renderer.displayBuffer();
    return;
  }

  // Bounds check
  if (currentPage < 0) currentPage = 0;
  if (currentPage > totalPages) currentPage = totalPages;

  if (isAtEndOfBook()) {
    READING_STATS.updateProgress(100, true, "", 100);
    renderEndOfBook();
    return;
  }

  // Load current page content
  PageStart next;
  loadPageAtOffset(pageStart(currentPage), currentPageLines, next);

  renderer.clearScreen();
  renderPage();

  // Save progress
  saveProgress();
}

void TxtReaderActivity::renderPage() {
  const int lineHeight = renderer.getLineHeight(cachedFontId);
  const int contentWidth = viewportWidth;

  // Render text lines with alignment
  auto renderLines = [&]() {
    int y = cachedOrientedMarginTop;
    for (const auto& line : currentPageLines) {
      if (!line.text.empty()) {
        const auto lineStyle = static_cast<EpdFontFamily::Style>(line.style);
        const int indentPx = line.indent * renderer.getSpaceWidth(cachedFontId, lineStyle) * 2;
        int x = cachedOrientedMarginLeft;

        // Upstream: a line that opens with a strong RTL run is laid out right-to-left,
        // so left/justified alignment becomes right alignment for it.
        const bool lineIsRtl = BidiUtils::startsWithRtl(line.text.c_str(), BidiUtils::RTL_PARAGRAPH_PROBE_DEPTH);
        uint8_t effectiveAlignment = line.alignment;
        if (lineIsRtl && (effectiveAlignment == CrossPointSettings::LEFT_ALIGN ||
                          effectiveAlignment == CrossPointSettings::JUSTIFIED)) {
          effectiveAlignment = CrossPointSettings::RIGHT_ALIGN;
        }

        // Apply text alignment
        switch (effectiveAlignment) {
          case CrossPointSettings::LEFT_ALIGN:
          default:
            // x already set to left margin
            break;
          case CrossPointSettings::CENTER_ALIGN: {
            int textWidth = getTextLineWidth(renderer, cachedFontId, line);
            x = cachedOrientedMarginLeft + (contentWidth - textWidth) / 2;
            break;
          }
          case CrossPointSettings::RIGHT_ALIGN: {
            int textWidth = getTextLineWidth(renderer, cachedFontId, line);
            x = cachedOrientedMarginLeft + contentWidth - textWidth;
            break;
          }
          case CrossPointSettings::JUSTIFIED:
            // For plain text, justified is treated as left-aligned
            // (true justification would require word spacing adjustments)
            break;
        }
        if (effectiveAlignment == CrossPointSettings::LEFT_ALIGN ||
            effectiveAlignment == CrossPointSettings::JUSTIFIED) {
          x += indentPx;
        } else if (effectiveAlignment == CrossPointSettings::RIGHT_ALIGN && lineIsRtl) {
          x -= indentPx;
        }

        if (line.spans.empty()) {
          renderer.drawText(cachedFontId, x, y, line.text.c_str(), true, lineStyle);
        } else {
          int spanX = x;
          for (const auto& span : line.spans) {
            const auto spanStyle = static_cast<EpdFontFamily::Style>(span.style);
            renderer.drawText(cachedFontId, spanX, y, span.text.c_str(), true, spanStyle);
            spanX += renderer.getTextAdvanceX(cachedFontId, span.text.c_str(), spanStyle);
          }
        }
      }
      y += lineHeight;
    }
  };

  // Font prewarm: scan pass accumulates text, then prewarm, then real render
  auto* fcm = renderer.getFontCacheManager();
  auto scope = fcm->createPrewarmScope();
  renderLines();      // scan pass — text accumulated, no drawing
  renderStatusBar();  // scan: a CJK title joins the batch prewarm
  scope.endScanAndPrewarm();

  // BW rendering
  renderLines();
  renderStatusBar();

  const bool forceFullRefresh = pendingForceFullRefresh;
  pendingForceFullRefresh = false;

  if (SETTINGS.textAntiAliasing && !renderer.isDarkMode()) {
    ReaderUtils::displayWithRefreshCycle(renderer, pagesUntilFullRefresh, forceFullRefresh);
    ReaderUtils::renderAntiAliased(renderer, [&renderLines]() { renderLines(); });
  } else {
    ReaderUtils::displayWithRefreshCycle(renderer, pagesUntilFullRefresh, forceFullRefresh);
  }
  // scope destructor clears font cache via FontCacheManager
}

void TxtReaderActivity::renderStatusBar() const {
  if (statusBarTemporarilyHidden) {
    return;
  }

  const float progress = totalPages > 0 ? (currentPage + 1) * 100.0f / totalPages : 0;
  std::string title;
  if (SETTINGS.statusBarSpec().showsTitle()) {
    title = txt->getTitle();
  }
  GUI.drawStatusBar(renderer, progress, currentPage + 1, totalPages, title);
}

void TxtReaderActivity::saveProgress() const {
  const uint8_t progressPercent =
      totalPages > 0 ? static_cast<uint8_t>(std::min(100, ((currentPage + 1) * 100) / totalPages)) : 0;
  READING_STATS.updateProgress(progressPercent, totalPages > 0 && currentPage + 1 >= totalPages, "", progressPercent);

  std::string progressPath = getStableProgressPath(stableBookId);
  if (!progressPath.empty()) {
    BookIdentity::ensureStableDataDir(stableBookId);
  } else {
    progressPath = getLegacyProgressPath(*txt);
  }
  // Page number (older records end here), then where its text starts: page
  // numbers change with the font, the margins and the status bar.
  const PageStart start = currentPage >= 0 && currentPage < totalPages ? pageStart(currentPage) : PageStart{};
  const uint8_t data[10] = {static_cast<uint8_t>(currentPage),
                            static_cast<uint8_t>(currentPage >> 8),
                            0,
                            0,
                            static_cast<uint8_t>(start.offset),
                            static_cast<uint8_t>(start.offset >> 8),
                            static_cast<uint8_t>(start.offset >> 16),
                            static_cast<uint8_t>(start.offset >> 24),
                            static_cast<uint8_t>(start.skip),
                            static_cast<uint8_t>(start.skip >> 8)};
  if (!ProgressFile::writeAtomicPath("TRS", progressPath, data, sizeof(data))) {
    LOG_ERR("TRS", "Failed to save progress: page %d", currentPage);
  }
}

bool TxtReaderActivity::readProgress(PageStart& position, int& page) {
  const std::string progressPath =
      ProgressFile::pathForReading(getStableProgressPath(stableBookId), getLegacyProgressPath(*txt));
  HalFile f;
  if (!Storage.openFileForRead("TRS", progressPath, f)) return false;
  uint8_t data[10];
  const int size = f.read(data, sizeof(data));
  f.close();
  if (size == 10) {
    position.offset = static_cast<uint32_t>(data[4]) | (static_cast<uint32_t>(data[5]) << 8) |
                      (static_cast<uint32_t>(data[6]) << 16) | (static_cast<uint32_t>(data[7]) << 24);
    position.skip = static_cast<uint16_t>(data[8] | (data[9] << 8));
    return true;
  }
  if (size != 4) return false;
  page = data[0] | (data[1] << 8);
  return offsetInOldIndex(page, position.offset);
}

bool TxtReaderActivity::offsetInOldIndex(const int page, uint32_t& offset) const {
  HalFile f;
  if (!Storage.openFileForRead("TRS", txt->getCachePath() + "/index.bin", f)) return false;
  uint32_t magic = 0;
  uint8_t version = 0;
  serialization::readPod(f, magic);
  serialization::readPod(f, version);
  if (magic != CACHE_MAGIC || version != OLD_CACHE_VERSION) return false;
  const size_t position = CACHE_HEADER_SIZE + static_cast<size_t>(page) * sizeof(uint32_t);
  return position + sizeof(uint32_t) <= f.size() && f.seek(position) &&
         f.read(&offset, sizeof(offset)) == sizeof(offset);
}

bool TxtReaderActivity::loadPageIndexCache() {
  // Cache file format (using serialization module):
  // - uint32_t: magic "TXTI"
  // - uint8_t: cache version
  // - uint32_t: file size (to validate cache)
  // - int32_t: viewport width
  // - int32_t: lines per page
  // - int32_t: font ID (to invalidate cache on font change)
  // - int32_t: screen margin (to invalidate cache on margin change)
  // - uint8_t: paragraph alignment (to invalidate cache on alignment change)
  // - uint32_t: total pages count
  // - N * uint32_t: page offsets
  // - Markdown only, N * uint16_t: characters of the page's first line shown before

  std::string cachePath = txt->getCachePath() + "/index.bin";
  HalFile f;
  if (!Storage.openFileForRead("TRS", cachePath, f)) {
    LOG_DBG("TRS", "No page index cache found");
    return false;
  }

  // Read and validate header using serialization module
  uint32_t magic;
  serialization::readPod(f, magic);
  if (magic != CACHE_MAGIC) {
    LOG_DBG("TRS", "Cache magic mismatch, rebuilding");
    return false;
  }

  uint8_t version;
  serialization::readPod(f, version);
  if (version != CACHE_VERSION) {
    LOG_DBG("TRS", "Cache version mismatch (%d != %d), rebuilding", version, CACHE_VERSION);
    return false;
  }

  uint32_t fileSize;
  serialization::readPod(f, fileSize);
  if (fileSize != txt->getFileSize()) {
    LOG_DBG("TRS", "Cache file size mismatch, rebuilding");
    return false;
  }

  int32_t cachedWidth;
  serialization::readPod(f, cachedWidth);
  if (cachedWidth != viewportWidth) {
    LOG_DBG("TRS", "Cache viewport width mismatch, rebuilding");
    return false;
  }

  int32_t cachedLines;
  serialization::readPod(f, cachedLines);
  if (cachedLines != linesPerPage) {
    LOG_DBG("TRS", "Cache lines per page mismatch, rebuilding");
    return false;
  }

  int32_t fontId;
  serialization::readPod(f, fontId);
  if (fontId != cachedFontId) {
    LOG_DBG("TRS", "Cache font ID mismatch (%d != %d), rebuilding", fontId, cachedFontId);
    return false;
  }

  int32_t margin;
  serialization::readPod(f, margin);
  if (margin != cachedScreenMargin) {
    LOG_DBG("TRS", "Cache screen margin mismatch, rebuilding");
    return false;
  }

  uint8_t alignment;
  serialization::readPod(f, alignment);
  if (alignment != cachedParagraphAlignment) {
    LOG_DBG("TRS", "Cache paragraph alignment mismatch, rebuilding");
    return false;
  }

  uint32_t numPages = 0;
  serialization::readPod(f, numPages);

  const bool markdown = txt->isMarkdown();
  const uint64_t entrySize = sizeof(uint32_t) + (markdown ? sizeof(uint16_t) : 0);
  if (numPages == 0 || CACHE_HEADER_SIZE + numPages * entrySize != f.size()) {
    LOG_DBG("TRS", "Cache is incomplete, rebuilding");
    return false;
  }

  const auto readAll = [&f, numPages](auto& values) {
    values.resize(numPages);
    const int bytes = static_cast<int>(numPages * sizeof(values[0]));
    return f.read(values.data(), bytes) == bytes;
  };
  if (!readAll(pageOffsets) || (markdown && !readAll(pageSkips))) {
    pageOffsets.clear();
    pageSkips.clear();
    return false;
  }

  totalPages = pageOffsets.size();
  LOG_DBG("TRS", "Loaded page index cache: %d pages", totalPages);
  return true;
}

void TxtReaderActivity::savePageIndexCache() const {
  std::string cachePath = txt->getCachePath() + "/index.bin";
  HalFile f;
  if (!Storage.openFileForWrite("TRS", cachePath, f)) {
    LOG_ERR("TRS", "Failed to save page index cache");
    return;
  }

  // Write header using serialization module
  serialization::writePod(f, CACHE_MAGIC);
  serialization::writePod(f, CACHE_VERSION);
  serialization::writePod(f, static_cast<uint32_t>(txt->getFileSize()));
  serialization::writePod(f, static_cast<int32_t>(viewportWidth));
  serialization::writePod(f, static_cast<int32_t>(linesPerPage));
  serialization::writePod(f, static_cast<int32_t>(cachedFontId));
  serialization::writePod(f, static_cast<int32_t>(cachedScreenMargin));
  serialization::writePod(f, cachedParagraphAlignment);
  serialization::writePod(f, static_cast<uint32_t>(pageOffsets.size()));

  // Write page offsets
  f.write(pageOffsets.data(), pageOffsets.size() * sizeof(pageOffsets[0]));
  f.write(pageSkips.data(), pageSkips.size() * sizeof(pageSkips[0]));

  LOG_DBG("TRS", "Saved page index cache: %d pages", totalPages);
}

ScreenshotInfo TxtReaderActivity::getScreenshotInfo() const {
  ScreenshotInfo info;
  info.readerType = ScreenshotInfo::ReaderType::Txt;
  if (txt) {
    const std::string t = txt->getTitle();
    snprintf(info.title, sizeof(info.title), "%s", t.c_str());
  }
  const int clampedPage = std::min(currentPage, std::max(0, totalPages - 1));
  info.currentPage = clampedPage + 1;
  info.totalPages = totalPages;
  info.progressPercent = totalPages > 0 ? static_cast<int>((clampedPage + 1) * 100.0f / totalPages + 0.5f) : 0;
  if (info.progressPercent > 100) info.progressPercent = 100;
  return info;
}
