#include "CrossPointState.h"

#include <HalStorage.h>
#include <JsonSettingsIO.h>
#include <Logging.h>
#include <Serialization.h>

#include <algorithm>
#include <string>

#include "util/TimeUtils.h"

namespace {
constexpr uint8_t STATE_FILE_VERSION = 6;
constexpr char STATE_FILE_BIN[] = "/.crosspoint/state.bin";
constexpr char STATE_FILE_JSON[] = "/.crosspoint/state.json";
constexpr char STATE_FILE_BAK[] = "/.crosspoint/state.bin.bak";
}  // namespace

CrossPointState CrossPointState::instance;

void KOReaderSyncSessionState::clear() {
  active = false;
  epubPath.clear();
  spineIndex = 0;
  page = 0;
  totalPagesInSpine = 0;
  paragraphIndex = 0;
  hasParagraphIndex = false;
  xhtmlSeekHint = 0;
  hasLocalKoReaderPosition = false;
  localKoReaderProgress.clear();
  localKoReaderPercentage = 0.0f;
  localChapterLabel.clear();
  intent = KOReaderSyncIntentState::COMPARE;
  outcome = KOReaderSyncOutcomeState::NONE;
  resultSpineIndex = 0;
  resultPage = 0;
  resultParagraphIndex = 0;
  resultHasParagraphIndex = false;
  resultLiIndex = 0;
  resultHasLiIndex = false;
  resultVisibleTextOffset = 0;
  resultHasVisibleTextOffset = false;
  resultXpathAnchorId.clear();
  exitToHomeAfterSync = false;
  autoPullEpubPath.clear();
}

void PendingBookmarkJumpState::clear() {
  active = false;
  bookPath.clear();
  spineIndex = 0;
  pageNumber = 0;
}

namespace {
// Packs a shuffle cycle (LCG seed/state plus remaining/total counts) into two persisted words.
void getLCG(uint32_t packedState, uint32_t packedCount, uint32_t& seed, uint32_t& state, uint16_t& indexesLeft,
            uint16_t& indexesTotal) {
  indexesLeft = packedCount >> 16;
  indexesTotal = packedCount & 0xffff;
  seed = packedState >> 16;
  state = packedState & 0xffff;
}

void setLCG(uint32_t& packedState, uint32_t& packedCount, uint32_t seedVal, uint32_t stateVal, uint16_t indexesLeftVal,
            uint16_t indexesTotalVal) {
  packedCount = (static_cast<uint32_t>(indexesLeftVal) << 16) | indexesTotalVal;
  packedState = (seedVal << 16) | (stateVal & 0xffff);
}
}  // namespace

void CrossPointState::getSleepLCG(uint32_t& seed, uint32_t& state, uint16_t& indexesLeft,
                                  uint16_t& indexesTotal) const {
  getLCG(sleepLcgState, sleepLcgCount, seed, state, indexesLeft, indexesTotal);
}

void CrossPointState::getSleepOverlayLCG(uint32_t& seed, uint32_t& state, uint16_t& indexesLeft,
                                         uint16_t& indexesTotal) const {
  getLCG(sleepOverlayLcgState, sleepOverlayLcgCount, seed, state, indexesLeft, indexesTotal);
}

void CrossPointState::setSleepLCG(uint32_t seed, uint32_t state, uint16_t indexesLeft, uint16_t indexesTotal) {
  setLCG(sleepLcgState, sleepLcgCount, seed, state, indexesLeft, indexesTotal);
}

void CrossPointState::setSleepOverlayLCG(uint32_t seed, uint32_t state, uint16_t indexesLeft, uint16_t indexesTotal) {
  setLCG(sleepOverlayLcgState, sleepOverlayLcgCount, seed, state, indexesLeft, indexesTotal);
}

bool CrossPointState::saveToFile() {
  Storage.mkdir("/.crosspoint");
  lastKnownValidTimestamp = std::max(lastKnownValidTimestamp, TimeUtils::getCurrentValidTimestamp());
  return JsonSettingsIO::saveState(*this, STATE_FILE_JSON);
}

bool CrossPointState::loadFromFile() {
  const std::string tempPath = std::string(STATE_FILE_JSON) + ".tmp";
  if (!Storage.exists(STATE_FILE_JSON) && Storage.exists(tempPath.c_str())) {
    if (Storage.rename(tempPath.c_str(), STATE_FILE_JSON)) {
      LOG_DBG("CPS", "Recovered state.json from interrupted temp file");
    }
  }

  // Try JSON first
  if (Storage.exists(STATE_FILE_JSON)) {
    String json = Storage.readFile(STATE_FILE_JSON);
    if (!json.isEmpty()) {
      return JsonSettingsIO::loadState(*this, json.c_str());
    }
  }

  // Fall back to binary migration
  if (Storage.exists(STATE_FILE_BIN)) {
    if (loadFromBinaryFile()) {
      if (saveToFile()) {
        Storage.rename(STATE_FILE_BIN, STATE_FILE_BAK);
        LOG_DBG("CPS", "Migrated state.bin to state.json");
        return true;
      } else {
        LOG_ERR("CPS", "Failed to save state during migration");
        return false;
      }
    }
  }

  return false;
}

void CrossPointState::recordUsefulStart(const uint8_t reminderThreshold) {
  if (reminderThreshold == 0 || syncDayReminderLatched) {
    return;
  }

  if (syncDayReminderStartCount < UINT8_MAX) {
    syncDayReminderStartCount++;
  }

  if (syncDayReminderStartCount >= reminderThreshold) {
    syncDayReminderLatched = true;
  }
}

void CrossPointState::registerValidTimeSync(const uint32_t validTimestamp) {
  if (validTimestamp > 0) {
    lastKnownValidTimestamp = validTimestamp;
    syncDayReminderStartCount = 0;
    syncDayReminderLatched = false;
  }
}

bool CrossPointState::shouldShowSyncDayReminder(const uint8_t reminderThreshold) const {
  if (reminderThreshold == 0) {
    return false;
  }

  return syncDayReminderLatched || syncDayReminderStartCount >= reminderThreshold;
}

bool CrossPointState::loadFromBinaryFile() {
  HalFile inputFile;
  if (!Storage.openFileForRead("CPS", STATE_FILE_BIN, inputFile)) {
    return false;
  }

  uint8_t version;
  serialization::readPod(inputFile, version);
  if (version > STATE_FILE_VERSION) {
    LOG_ERR("CPS", "Deserialization failed: Unknown version %u", version);
    inputFile.close();
    return false;
  }

  lastSleepImageIndex = UINT16_MAX;
  serialization::readString(inputFile, openEpubPath);
  if (version >= 2) {
    uint8_t legacyLastSleep = UINT8_MAX;
    serialization::readPod(inputFile, legacyLastSleep);
    if (legacyLastSleep != UINT8_MAX) {
      lastSleepImageIndex = legacyLastSleep;
    }
  }

  if (version >= 3) {
    serialization::readPod(inputFile, readerActivityLoadCount);
  }

  if (version >= 4) {
    serialization::readPod(inputFile, lastSleepFromReader);
  } else {
    lastSleepFromReader = false;
  }

  if (version >= 5) {
    serialization::readPod(inputFile, lastKnownValidTimestamp);
  } else {
    lastKnownValidTimestamp = 0;
  }

  if (version >= 6) {
    serialization::readPod(inputFile, syncDayReminderStartCount);
    serialization::readPod(inputFile, syncDayReminderLatched);
  } else {
    syncDayReminderStartCount = 0;
    syncDayReminderLatched = false;
  }

  inputFile.close();
  return true;
}
