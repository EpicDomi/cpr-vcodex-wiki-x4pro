#pragma once
#include <cstdint>
#include <string>

enum class KOReaderSyncIntentState : uint8_t {
  COMPARE = 0,
  PULL_REMOTE = 1,
  PUSH_LOCAL = 2,
  AUTO_PUSH = 3,
  AUTO_PULL = 4,
};

enum class KOReaderSyncOutcomeState : uint8_t {
  NONE = 0,
  PENDING = 1,
  CANCELLED = 2,
  FAILED = 3,
  UPLOAD_COMPLETE = 4,
  APPLIED_REMOTE = 5,
};

struct PendingBookmarkJumpState {
  bool active = false;
  std::string bookPath;
  uint16_t spineIndex = 0;
  uint16_t pageNumber = 0;
  void clear();
};

struct KOReaderSyncSessionState {
  bool active = false;
  std::string epubPath;
  int spineIndex = 0;
  int page = 0;
  int totalPagesInSpine = 0;
  uint16_t paragraphIndex = 0;
  bool hasParagraphIndex = false;
  uint32_t xhtmlSeekHint = 0;
  bool hasLocalKoReaderPosition = false;
  std::string localKoReaderProgress;
  float localKoReaderPercentage = 0.0f;
  std::string localChapterLabel;
  KOReaderSyncIntentState intent = KOReaderSyncIntentState::COMPARE;
  KOReaderSyncOutcomeState outcome = KOReaderSyncOutcomeState::NONE;
  int resultSpineIndex = 0;
  int resultPage = 0;
  uint16_t resultParagraphIndex = 0;
  bool resultHasParagraphIndex = false;
  // Mirrors CrossPointPosition (lib/KOReaderSync/ProgressMapper.h) after the
  // upstream merge: liIndex/hasLiIndex replace listItemIndex/hasListItemIndex,
  // visibleTextOffset and xpathAnchorId are new.
  uint16_t resultLiIndex = 0;
  bool resultHasLiIndex = false;
  uint32_t resultVisibleTextOffset = 0;
  bool resultHasVisibleTextOffset = false;
  std::string resultXpathAnchorId;
  bool exitToHomeAfterSync = false;
  std::string autoPullEpubPath;
  void clear();
};

class CrossPointState {
  // Static instance
  static CrossPointState instance;

 public:
  static constexpr uint8_t SLEEP_AVOID_REPEAT_LOOKBACK = 5;

  std::string openEpubPath;
  // Shuffle-cycle state per pool (see SleepActivity): every image is shown once before any repeats.
  uint32_t sleepLcgCount = 0;
  uint32_t sleepLcgState = 0;
  uint32_t sleepOverlayLcgCount = 0;
  uint32_t sleepOverlayLcgState = 0;
  // Last full-screen sleep image index, for the sequential order setting (UINT16_MAX = none yet).
  uint16_t lastSleepImageIndex = UINT16_MAX;
  uint8_t readerActivityLoadCount = 0;
  bool lastSleepFromReader = false;
  // One-shot wake target; only set after the active flashcard session is saved.
  std::string flashcardResumePath;
  // Cleared once the boot screen has been shown; set again before a persisted
  // sleep so the next cold boot shows it (upstream Quick Resume / persisted sleep wake).
  bool showBootScreen = true;
  uint32_t lastKnownValidTimestamp = 0;
  uint32_t lastReadingStatsBackupDayOrdinal = 0;
  uint8_t syncDayReminderStartCount = 0;
  bool syncDayReminderLatched = false;
  KOReaderSyncSessionState koReaderSyncSession;
  PendingBookmarkJumpState pendingBookmarkJump;
  ~CrossPointState() = default;

  // Get singleton instance
  static CrossPointState& getInstance() { return instance; }

  bool saveToFile();

  bool loadFromFile();
  void getSleepLCG(uint32_t& seed, uint32_t& state, uint16_t& indexesLeft, uint16_t& indexesTotal) const;
  void getSleepOverlayLCG(uint32_t& seed, uint32_t& state, uint16_t& indexesLeft, uint16_t& indexesTotal) const;
  void setSleepLCG(uint32_t seed, uint32_t state, uint16_t indexesLeft, uint16_t indexesTotal);
  void setSleepOverlayLCG(uint32_t seed, uint32_t state, uint16_t indexesLeft, uint16_t indexesTotal);
  void recordUsefulStart(uint8_t reminderThreshold);
  void registerValidTimeSync(uint32_t validTimestamp);
  bool shouldShowSyncDayReminder(uint8_t reminderThreshold) const;

 private:
  bool loadFromBinaryFile();
};

// Helper macro to access settings
#define APP_STATE CrossPointState::getInstance()
