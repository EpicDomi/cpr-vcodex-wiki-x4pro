#pragma once

#include <cstdint>
#include <functional>
#include <string>
#include <type_traits>
#include <utility>
#include <variant>

struct WifiResult {
  bool connected = false;
  std::string ssid;
  std::string ip;
};

struct KeyboardResult {
  std::string text;
  int suggestion = -1;  // a live suggestion chosen instead of OK
};

struct MenuResult {
  int action = -1;
  uint8_t orientation = 0;
  uint8_t pageTurnOption = 0;
};

struct ChapterResult {
  int spineIndex = 0;
  std::string anchor;
};

struct PercentResult {
  int percent = 0;
};

struct IntervalResult {
  uint32_t value = 0;
};

struct PageResult {
  uint32_t page = 0;
};

struct BookmarkResult {
  int spineIndex = 0;
  uint32_t page = 0;
  bool hasVisibleTextOffset = false;
  uint32_t visibleTextOffset = 0;
  int bookmarkIndex = -1;
};

struct SyncResult {
  int spineIndex = 0;
  int page = 0;
  uint16_t paragraphIndex = 0;
  bool hasParagraphIndex = false;
  uint16_t listItemIndex = 0;
  bool hasListItemIndex = false;
};

struct ClippingResult {
  enum class Action : uint8_t { Clip, Lookup, Bookmark, Wiki };
  Action action = Action::Clip;
  std::string text;
  uint16_t startPageOffset = 0;
  uint16_t endPageOffset = 0;
  uint16_t startWordIndex = 0;
  uint16_t endWordIndex = 0;
  uint16_t wordCount = 0;
  uint32_t startOffset = UINT32_MAX;
  uint32_t endOffset = UINT32_MAX;
  // True when the cursor (not the anchor) was on the first word, i.e. the selection was extended leftwards.
  bool cursorAtStart = false;
};

struct ProgressChangeResult {
  int spineIndex = 0;
  int page = 0;
  int totalPages = 0;
  std::string xpath;
  float percentage = 0.0f;
  bool hasSavedProgress = false;
  // Exact visible-codepoint offset within spineIndex, when the source (a bookmark) has one.
  // Preferred over xpath/percentage on resolution: it is immune to re-pagination.
  bool hasVisibleTextOffset = false;
  uint32_t visibleTextOffset = 0;
};

enum class NetworkMode;

struct NetworkModeResult {
  NetworkMode mode;
};

struct FootnoteResult {
  std::string href;
};

struct FilePathResult {
  std::string path;
};

// A link chosen in a wiki viewer (table cells): the reader follows it.
struct WikiLinkResult {
  uint32_t article = 0;
  uint32_t place = 0;  // section index, or an anchor hash when `anchored`
  bool anchored = false;
};

// "Wiki home" chosen in the article menu, as opposed to plain Back.
struct WikiHomeResult {};

struct FlashcardSessionResult {
  std::string deckId;
  std::string deckPath;
  std::string deckTitle;
  int reviewed = 0;
  int correct = 0;
  int failed = 0;
  int skipped = 0;
  int newSeen = 0;
  int dueRemaining = 0;
  int totalCards = 0;
  int seenCards = 0;
  int unseenCards = 0;
  int dueCards = 0;
  int masteredCards = 0;
  int successRatePercent = 0;
  int sessionCount = 0;
};

using ResultVariant =
    std::variant<std::monostate, WifiResult, KeyboardResult, MenuResult, ChapterResult, PercentResult, IntervalResult,
                 PageResult, BookmarkResult, SyncResult, ClippingResult, ProgressChangeResult, NetworkModeResult,
                 FootnoteResult, FilePathResult, FlashcardSessionResult, WikiLinkResult, WikiHomeResult>;

struct ActivityResult {
  bool isCancelled = false;
  ResultVariant data;

  explicit ActivityResult() = default;

  template <typename ResultType>
    requires std::is_constructible_v<ResultVariant, ResultType&&>
  // cppcheck-suppress noExplicitConstructor
  ActivityResult(ResultType&& result) : data{std::forward<ResultType>(result)} {}
};

using ActivityResultHandler = std::function<void(const ActivityResult&)>;
