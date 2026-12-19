#include <Arduino.h>
#include <BlePageTurner.h>
#include <BoardConfig.h>
#include <Epub.h>
#include <FontCacheManager.h>
#include <FontDecompressor.h>
#include <GfxRenderer.h>
#include <HalClock.h>
#include <HalDisplay.h>
#include <HalFrontlight.h>
#include <HalGPIO.h>
#include <HalMemory.h>
#include <HalPowerManager.h>
#include <HalStorage.h>
#include <HalSystem.h>
#include <HalTiltSensor.h>
#include <I18n.h>
#include <Logging.h>
#include <Memory.h>
#include <PerfLog.h>
#include <SPI.h>
#include <TrustedTime.h>
#include <VectorFontSupport.h>
#include <WiFi.h>
#include <XteinkDetect.h>
#ifdef CROSSPOINT_PACKED_BUILTIN_FONTS
#include <BuiltinFontsShared.generated.h>
#else
// Builds and runs, but without the shared tables and compact glyph records.
#warning "share_builtin_tables.py did not run; built-in fonts are unpacked and use more flash"
#include <builtinFonts/all.h>
#endif
#include <esp_ota_ops.h>
#if FREEINK_CAP_TOUCH
#include <esp_sntp.h>
#endif
#include <esp_heap_caps.h>
#include <esp_wifi.h>
#include <time.h>

#include <algorithm>
#include <atomic>
#include <cctype>
#include <cerrno>
#include <cstdarg>
#include <cstdlib>
#include <cstring>
#include <utility>
#include <vector>

#include "AchievementsStore.h"
#include "CrossPointSettings.h"
#include "CrossPointState.h"
#include "FavoritesStore.h"
#include "FlashcardsStore.h"
#include "KOReaderCredentialStore.h"
#include "LcpPassphraseStore.h"
#include "MappedInputManager.h"
#include "OpdsServerStore.h"
#include "OpdsTokenStore.h"
#include "ReadingStatsStore.h"
#include "RecentBooksStore.h"
#include "SdCardFontGlobals.h"
#include "SdCardFontSystem.h"
#include "SilentRestart.h"
#include "UiFontSelection.h"
#include "WifiCredentialStore.h"
#include "activities/Activity.h"
#include "activities/ActivityManager.h"
#include "activities/apps/FlashcardsAppActivity.h"
#include "activities/reader/KOReaderSyncActivity.h"
#include "activities/settings/KOReaderAuthActivity.h"
#include "activities/settings/OtaUpdateActivity.h"
#include "activities/settings/SdFirmwareUpdateActivity.h"
#include "components/UITheme.h"
#include "fontIds.h"
#include "fork/PerfLogWriter.h"
#include "network/KOReaderSyncRecovery.h"
#include "network/CrossPointWebServer.h"
#include "platform/UsbSerialJtagHandoff.h"
#include "util/BootRecovery.h"
#include "sync/SyncEngine.h"
#include "util/ButtonNavigator.h"
#include "util/CprVcodexLogs.h"
#include "util/NetworkMemory.h"
#include "util/PluginEvents.h"
#include "util/ScreenshotUtil.h"
#include "util/SlideSwitch.h"
#include "util/TimeUtils.h"
#include "util/TaskWatchdog.h"
#include "util/Timezones.h"
#include "version.h"

#if CROSSPOINT_VECTOR_FONTS
// Rendering (incl. FreeType TTF rasterization) runs on the Arduino loop task.
// The default 8 KB stack overflows inside FreeType's FT_Open_Face / variable-font
// parsing. This runtime override applies even with the prebuilt (dio_opi) core,
// where CONFIG_ARDUINO_LOOP_STACK_SIZE from sdkconfig is baked in and ignored.
// Vector-font boards only: without TTF the stock loop stack has always sufficed,
// and non-PSRAM boards need the 16KB back in DRAM.
SET_LOOP_TASK_STACK_SIZE(24 * 1024)
#endif

GfxRenderer renderer(display);
MappedInputManager mappedInputManager(gpio, renderer);
ActivityManager activityManager(renderer, mappedInputManager);
FontDecompressor fontDecompressor;
SdCardFontSystem sdFontSystem;
FontCacheManager fontCacheManager(renderer.getFontMap(), renderer.getSdCardFonts(), renderer.getTtfFonts());
static unsigned long allowSleepAt = 0;

// Debug hook: CMD:WIFI:<ssid>:<password> over serial joins WiFi and starts
// the web server directly, bypassing on-device button navigation. Useful for
// exercising the web server (e.g. reproducing network-related bugs) without
// physical access to the device.
static bool debugWifiConnecting = false;
static unsigned long debugWifiStartedAt = 0;
// A join that has not finished by then is a bad network or credentials; the
// hook gives up so the device can return to its normal sleep behavior.
static constexpr unsigned long kWifiDebugConnectTimeoutMs = 30000;
static std::unique_ptr<CrossPointWebServer> debugWebServer;

// Fonts: built-in reader families (Bookerly default, Noto Sans). 14 pt always;
// the other sizes are left out of OMIT_FONTS builds.
EpdFont bookerly14RegularFont(&bookerly_14_regular);
EpdFont bookerly14BoldFont(&bookerly_14_bold);
EpdFont bookerly14ItalicFont(&bookerly_14_italic);
EpdFont bookerly14BoldItalicFont(&bookerly_14_bolditalic);
EpdFontFamily bookerly14FontFamily(14, &bookerly14RegularFont, &bookerly14BoldFont, &bookerly14ItalicFont,
                                   &bookerly14BoldItalicFont);
#ifndef OMIT_FONTS
EpdFont bookerly10RegularFont(&bookerly_10_regular);
EpdFont bookerly10BoldFont(&bookerly_10_bold);
EpdFont bookerly10ItalicFont(&bookerly_10_italic);
EpdFont bookerly10BoldItalicFont(&bookerly_10_bolditalic);
EpdFontFamily bookerly10FontFamily(10, &bookerly10RegularFont, &bookerly10BoldFont, &bookerly10ItalicFont,
                                   &bookerly10BoldItalicFont);
EpdFont bookerly12RegularFont(&bookerly_12_regular);
EpdFont bookerly12BoldFont(&bookerly_12_bold);
EpdFont bookerly12ItalicFont(&bookerly_12_italic);
EpdFont bookerly12BoldItalicFont(&bookerly_12_bolditalic);
EpdFontFamily bookerly12FontFamily(12, &bookerly12RegularFont, &bookerly12BoldFont, &bookerly12ItalicFont,
                                   &bookerly12BoldItalicFont);
EpdFont bookerly16RegularFont(&bookerly_16_regular);
EpdFont bookerly16BoldFont(&bookerly_16_bold);
EpdFont bookerly16ItalicFont(&bookerly_16_italic);
EpdFont bookerly16BoldItalicFont(&bookerly_16_bolditalic);
EpdFontFamily bookerly16FontFamily(16, &bookerly16RegularFont, &bookerly16BoldFont, &bookerly16ItalicFont,
                                   &bookerly16BoldItalicFont);
EpdFont bookerly18RegularFont(&bookerly_18_regular);
EpdFont bookerly18BoldFont(&bookerly_18_bold);
EpdFont bookerly18ItalicFont(&bookerly_18_italic);
EpdFont bookerly18BoldItalicFont(&bookerly_18_bolditalic);
EpdFontFamily bookerly18FontFamily(18, &bookerly18RegularFont, &bookerly18BoldFont, &bookerly18ItalicFont,
                                   &bookerly18BoldItalicFont);
#endif  // OMIT_FONTS
#if CPR_BUILTIN_SANS
EpdFont notosans14RegularFont(&notosans_14_regular);
EpdFont notosans14BoldFont(&notosans_14_bold);
EpdFont notosans14ItalicFont(&notosans_14_italic);
EpdFont notosans14BoldItalicFont(&notosans_14_bolditalic);
EpdFontFamily notosans14FontFamily(14, &notosans14RegularFont, &notosans14BoldFont, &notosans14ItalicFont,
                                   &notosans14BoldItalicFont);
#ifndef OMIT_FONTS
EpdFont notosans10RegularFont(&notosans_10_regular);
EpdFont notosans10BoldFont(&notosans_10_bold);
EpdFont notosans10ItalicFont(&notosans_10_italic);
EpdFont notosans10BoldItalicFont(&notosans_10_bolditalic);
EpdFontFamily notosans10FontFamily(10, &notosans10RegularFont, &notosans10BoldFont, &notosans10ItalicFont,
                                   &notosans10BoldItalicFont);
EpdFont notosans12RegularFont(&notosans_12_regular);
EpdFont notosans12BoldFont(&notosans_12_bold);
EpdFont notosans12ItalicFont(&notosans_12_italic);
EpdFont notosans12BoldItalicFont(&notosans_12_bolditalic);
EpdFontFamily notosans12FontFamily(12, &notosans12RegularFont, &notosans12BoldFont, &notosans12ItalicFont,
                                   &notosans12BoldItalicFont);
EpdFont notosans16RegularFont(&notosans_16_regular);
EpdFont notosans16BoldFont(&notosans_16_bold);
EpdFont notosans16ItalicFont(&notosans_16_italic);
EpdFont notosans16BoldItalicFont(&notosans_16_bolditalic);
EpdFontFamily notosans16FontFamily(16, &notosans16RegularFont, &notosans16BoldFont, &notosans16ItalicFont,
                                   &notosans16BoldItalicFont);
EpdFont notosans18RegularFont(&notosans_18_regular);
EpdFont notosans18BoldFont(&notosans_18_bold);
EpdFont notosans18ItalicFont(&notosans_18_italic);
EpdFont notosans18BoldItalicFont(&notosans_18_bolditalic);
EpdFontFamily notosans18FontFamily(18, &notosans18RegularFont, &notosans18BoldFont, &notosans18ItalicFont,
                                   &notosans18BoldItalicFont);
#endif  // OMIT_FONTS
#endif  // CPR_BUILTIN_SANS

EpdFont smallFont(&ubuntu_8_regular);
EpdFontFamily smallFontFamily(8, &smallFont);

EpdFont ui10RegularFont(&ubuntu_10_regular);
EpdFont ui10BoldFont(&ubuntu_10_bold);
EpdFontFamily ui10FontFamily(10, &ui10RegularFont, &ui10BoldFont);

EpdFont ui12RegularFont(&ubuntu_12_regular);
EpdFont ui12BoldFont(&ubuntu_12_bold);
EpdFontFamily ui12FontFamily(12, &ui12RegularFont, &ui12BoldFont);

namespace {

bool shouldUseNotoUiFonts(const Language lang) {
#if defined(OMIT_FONTS) || !CPR_BUILTIN_SANS
  (void)lang;
  return false;
#else
  return lang == Language::VI;
#endif
}

void applyUiFontsForLanguage(const Language lang) {
  renderer.insertFont(SMALL_FONT_ID, smallFontFamily);

#if defined(OMIT_FONTS) || !CPR_BUILTIN_SANS
  (void)lang;
  renderer.insertFont(UI_10_FONT_ID, ui10FontFamily);
  renderer.insertFont(UI_12_FONT_ID, ui12FontFamily);
#else
  if (shouldUseNotoUiFonts(lang)) {
    // Keep Vietnamese UI at 10 pt for both slots to preserve existing layouts
    // while still providing full glyph coverage.
    renderer.insertFont(UI_10_FONT_ID, notosans10FontFamily);
    renderer.insertFont(UI_12_FONT_ID, notosans10FontFamily);
    LOG_INF("MAIN", "UI fonts: Noto Sans 8/10/10 for language %s", I18N.getLanguageName(lang));
    return;
  }

  renderer.insertFont(UI_10_FONT_ID, ui10FontFamily);
  renderer.insertFont(UI_12_FONT_ID, ui12FontFamily);
#endif

  LOG_INF("MAIN", "UI fonts: default UI stack for language %s", I18N.getLanguageName(lang));
}

}  // namespace

void refreshUiFontsForCurrentLanguage() { applyUiFontsForLanguage(I18N.getLanguage()); }
void useLanguageSelectionUiFonts() {
  // The built-in Ubuntu UI faces cover every language name, including Hebrew
  // and Vietnamese. The Noto Sans reader face used for Vietnamese UI lacks Hebrew.
  applyUiFontsForLanguage(Language::EN);
}

// Definitions for SilentRestart.h. RTC_NOINIT survives ESP.restart() but not power loss.
RTC_NOINIT_ATTR uint32_t silentRebootMagic;
RTC_NOINIT_ATTR uint32_t silentRebootTarget;
RTC_NOINIT_ATTR uint32_t silentRebootPayload;
RTC_NOINIT_ATTR KOReaderRecovery::Record koReaderRebootRecord;
constexpr uint32_t SILENT_REBOOT_MAGIC = 0xC1EAB007;
constexpr uint32_t SILENT_REBOOT_TARGET_HOME = 0;
constexpr uint32_t SILENT_REBOOT_TARGET_READER = 1;
constexpr uint32_t SILENT_REBOOT_TARGET_OTA = 2;
constexpr uint32_t SILENT_REBOOT_TARGET_SETTINGS = 3;
constexpr uint32_t SILENT_REBOOT_TARGET_JOIN_NETWORK = 4;
constexpr uint32_t SILENT_REBOOT_TARGET_KOREADER = 5;
constexpr uint32_t SILENT_REBOOT_TARGET_MAX = SILENT_REBOOT_TARGET_KOREADER;
constexpr uint32_t SILENT_REBOOT_LIGHT_ON = 1U << 0;
constexpr uint32_t SILENT_REBOOT_SUPPRESS_POWER = 1U << 1;

// How the device is coming back to life, resolved once at boot. Both resume
// flows suppress the splash and leave the panel holding its pre-boot frame; a
// plain boot shows the splash. See setup() for the resolution.
enum class BootResume : uint8_t {
  Splash,          // cold boot, flash, panic, or plain reboot
  Silent,          // heap-defrag ESP.restart() (RTC flag; lost on power loss)
  SplashlessWake,  // wake from deep sleep with the splash suppressed by the SD flag
};

// Latched true once enterDeepSleep() commits to sleeping, before it tears down
// the current activity. WiFi activities call silentRestart() in onExit() to
// clear heap fragmentation on the way out, but deep sleep is a full chip reset
// on wake and already clears the heap, so rebooting here would just power the
// device back up against the user's sleep gesture. Never cleared:
// startDeepSleep() does not return, so a set latch only ends at the wakeup reset.
static bool deepSleepInProgress = false;
static unsigned long lastInputTime = 0;

// Screens that block auto-sleep can hold one static image for as long as they
// run. Once input stops, power the panel down as sleep does; the next paint wakes it.
// The EEGO A4 does this on every screen, as its stock firmware does: its panel
// fuzzes and shows earlier screens when left powered. Its driver times the
// power-off itself, 500 ms after the last refresh, whatever the input does.
static void idleDisplayWhileAwake() {
  if (!BoardConfig::isEegoA4() && (!activityManager.preventAutoSleep() || millis() - lastInputTime < 30000)) return;
  RenderLock lock(RenderLock::Mode::Try);
  if (lock.ownsLock()) display.controllerIdle();
}

#if FREEINK_CAP_TOUCH
static bool finishWifiSessionWithoutRestart() {
  if (!BoardConfig::hasTouch()) return false;
  // Preserve the fork's peripheral state across Wi-Fi activity exits.
  if (esp_sntp_enabled()) esp_sntp_stop();
  WiFi.mode(WIFI_OFF);
  delay(100);
  // Fork: other boards reboot here and setup() reloads what the Wi-Fi session
  // released (NetworkMemory::prepareBeforeNetwork). Ending the session in place
  // has to reload it, or the emptied reading stats stay in memory and the next
  // save replaces the real file with them.
  NetworkMemory::restoreAfterNetwork(renderer, "MAIN", "wifi-session-end", READING_STATS.isReleasedForNetwork());
  return true;
}
#endif

// A silent restart is internal maintenance, so the light must come back exactly
// as the user left it. SETTINGS.frontlightOn is the saved preference and
// legitimately diverges from the live state (a wake with Restore Light on Wake
// off leaves the light off while the saved "was on" preference is kept), so
// carry the live state across the reboot instead of re-deriving it from
// settings. Cleared with the magic in setup().
static void armSilentReboot(const uint32_t target) {
  silentRebootTarget = target;
  silentRebootPayload = Frontlight.isOn() ? SILENT_REBOOT_LIGHT_ON : 0;
  if (mappedInputManager.suppressPowerAfterRestart()) silentRebootPayload |= SILENT_REBOOT_SUPPRESS_POWER;
  silentRebootMagic = SILENT_REBOOT_MAGIC;
}

// Returns instead of rebooting when sleep supersedes the reboot; callers keep
// running in that case.
static void silentRestartTo(const uint32_t target, const char* targetName) {
  if (deepSleepInProgress) return;  // sleeping supersedes the heap-defrag reboot
#if FREEINK_CAP_TOUCH
  if (finishWifiSessionWithoutRestart()) return;
#endif
  armSilentReboot(target);
  LOG_DBG("MAIN", "Silent restart (target=%s)", targetName);
  // E-ink retains the previous frame until the target's first paint lands
  // (~2-3s). Without an overlay, users don't see the reboot and fire input
  // through to the new activity. On Home, Select on the default
  // selectorIndex=0 opens the most-recent book, looking like a trampoline back
  // to the reader they just exited.
  GUI.drawPopup(renderer, tr(STR_LOADING_POPUP));
  delay(50);
  ESP.restart();
}

void silentRestart() { silentRestartTo(SILENT_REBOOT_TARGET_HOME, "home"); }

void silentRestartToReader() { silentRestartTo(SILENT_REBOOT_TARGET_READER, "reader"); }

void silentRestartToSettings() { silentRestartTo(SILENT_REBOOT_TARGET_SETTINGS, "settings"); }

void silentRestartToJoinNetwork() {
  if (deepSleepInProgress) return;
#if FREEINK_CAP_TOUCH
  // A software reset would cycle touch/frontlight rails; those boards proceed
  // into Join Network without the fresh-heap reboot (return, don't stop WiFi —
  // this runs on the way *in*, unlike the exit-time silentRestart()).
  if (BoardConfig::hasTouch()) return;
#endif
  armSilentReboot(SILENT_REBOOT_TARGET_JOIN_NETWORK);
  LOG_DBG("MAIN", "Silent restart (target=join-network)");
  GUI.drawPopup(renderer, tr(STR_LOADING_POPUP));
  delay(50);
  ESP.restart();
}

void restartToHomeAfterStorageHandoff() {
  if (deepSleepInProgress) return;  // sleeping supersedes the storage handoff reboot
  armSilentReboot(SILENT_REBOOT_TARGET_HOME);
  LOG_DBG("MAIN", "Restart after storage handoff (target=home)");
  GUI.drawPopup(renderer, tr(STR_LOADING_POPUP));
  delay(50);
  handoffUsbOtgToSerialJtag();
  ESP.restart();
}

void silentRestartToOta() {
  if (deepSleepInProgress) return;
  // Adapted from CrossInk's silentRestartToNetwork(OTA). The token is consumed
  // once in setup(), so an interrupted boot cannot loop back into the updater.
  armSilentReboot(SILENT_REBOOT_TARGET_OTA);
  GUI.drawPopup(renderer, tr(STR_LOADING_POPUP));
  delay(50);
  ESP.restart();
}

static bool supportsKOReaderRecovery() {
  // Restrict the workaround to the no-PSRAM X3/X4. In particular, a reset must
  // not cycle the externally powered touch/frontlight rails on other boards.
  return !BoardConfig::hasTouch() && (BoardConfig::ACTIVE.board == BoardConfig::Board::XteinkX3 ||
                                      BoardConfig::ACTIVE.board == BoardConfig::Board::XteinkX4);
}

static const KOReaderProfile* validatedKOReaderRecoveryProfile(const KOReaderRecoveryRequest& request) {
  if (!KOReaderRecovery::validRequest(request)) return nullptr;
  const auto* profile = KOREADER_STORE.getProfile(request.profileIndex);
  if (!profile || profile->username.empty() || profile->password.empty()) return nullptr;
  const uint32_t identity =
      KOReaderRecovery::profileIdentity(profile->username, KOReaderCredentialStore::resolveBaseUrl(profile->serverUrl));
  return KOReaderRecovery::matchesProfile(request, KOREADER_STORE.getCount(), KOREADER_STORE.getActiveIndex(), identity)
             ? profile
             : nullptr;
}

bool silentRestartToKOReader(const KOReaderRecoveryRequest& request) {
  koReaderRebootRecord = {};
  if (deepSleepInProgress || !supportsKOReaderRecovery() || !validatedKOReaderRecoveryProfile(request)) return false;
  // A restart must never discard an unsaved credential edit. Existing profile
  // storage owns the password; the RTC record contains only an identity check.
  if (!KOREADER_STORE.saveToFile()) {
    LOG_ERR("KOSync", "Cannot save profile before memory recovery; keeping failure screen");
    return false;
  }
  if (!KOReaderRecovery::arm(koReaderRebootRecord, request)) return false;
  armSilentReboot(SILENT_REBOOT_TARGET_KOREADER);
  LOG_INF("KOSync", "Restarting once after rejected TLS preflight (operation=%u)",
          static_cast<unsigned>(request.operation));
  GUI.drawPopup(renderer, tr(STR_LOADING_POPUP));
  delay(50);
  ESP.restart();
  return true;
}

void toggleFrontlight() {
  if (!Frontlight.present()) return;
  const bool lightOn = !Frontlight.isOn();
  Frontlight.setOn(lightOn);
  SETTINGS.frontlightOn = lightOn ? 1 : 0;
  SETTINGS.saveToFile();
  LOG_INF("LIGHT", "Frontlight toggled %s", lightOn ? "on" : "off");
}

// Applies the slide switch's position to the bound function at boot, on each
// change, and when its binding changes; the physical position stays the source
// of truth, as on stock.
void handleSlideSwitch() {
  static int appliedAction = -1;
  static int appliedOn = -1;
  if (!gpio.hasToggleSwitch()) return;
  // Compare the position, not the change edge: transfer loops poll input and
  // clear the edge before this runs.
  const bool on = gpio.isToggleSwitchOn();
  if (appliedAction == SETTINGS.slideSwitchAction && appliedOn == static_cast<int>(on)) return;
  appliedAction = SETTINGS.slideSwitchAction;
  appliedOn = on;
  switch (SETTINGS.slideSwitchAction) {
    case CrossPointSettings::SLIDE_SWITCH_NIGHT_MODE:
      if ((SETTINGS.screenInverted != 0) == on) return;
      SETTINGS.screenInverted = on ? 1 : 0;
      break;
    case CrossPointSettings::SLIDE_SWITCH_TOUCH_CONTROLS:
      if ((SETTINGS.touchReaderControls != CrossPointSettings::TOUCH_READER_OFF) == on) return;
      SETTINGS.touchReaderControls = on ? CrossPointSettings::TOUCH_READER_ON : CrossPointSettings::TOUCH_READER_OFF;
      break;
    default:
      // Also compare the saved state: setup() lit the light from the switch
      // without updating it.
      if (!Frontlight.present() || (Frontlight.isOn() == on && (SETTINGS.frontlightOn != 0) == on)) return;
      Frontlight.setOn(on);
      SETTINGS.frontlightOn = on ? 1 : 0;
      break;
  }
  SETTINGS.saveToFile();
  activityManager.requestUpdate();
  LOG_INF("SWITCH", "Slide switch %s", on ? "on" : "off");
}

// Bluetooth page turner (lib/BlePageTurner): what the module may ask of this firmware. The module
// owns the radio; loop() tells it what is on screen, and the screen changes and sleep ask it to stop.
namespace pageturner {
std::atomic<bool> holdsCpu{false};

bleturner::Heap heap() {
  const auto h = HalMemory::getInternalHeap();
  return {h.freeBytes, h.largestBlockBytes};
}

// Runs on the radio's start task. Only TRIES the render lock: the render task can hold it through a
// chapter build that is waiting for this very radio.
bool releaseCaches() {
  RenderLock lock(RenderLock::Mode::Try);
  if (!lock.ownsLock()) return false;
  fontCacheManager.releaseSdFontCaches();
  return true;
}

bool deliver(const bleturner::Action action) {
  switch (action) {
    case bleturner::Action::NextPage:
      return activityManager.remoteTurn(true, false);
    case bleturner::Action::PrevPage:
      return activityManager.remoteTurn(false, false);
    case bleturner::Action::NextChapter:
      return activityManager.remoteTurn(true, true);
    case bleturner::Action::PrevChapter:
      return activityManager.remoteTurn(false, true);
    case bleturner::Action::Confirm:
      return activityManager.remoteClick(RemoteButton::Confirm);
    case bleturner::Action::Back:
      return activityManager.remoteClick(RemoteButton::Back);
    case bleturner::Action::ReaderMenu:
      return activityManager.remoteShortcut(true);
    case bleturner::Action::SaveQuote:
      return activityManager.remoteShortcut(false);
    case bleturner::Action::None:
      return false;
  }
  return false;
}

bool yieldForRadio() { return true; }        // the reader keeps no parser alive between pages
bool fileTransferActive() { return false; }  // file transfer is a screen of its own: the radio is off there
void restartIntoBook() { silentRestartToReader(); }

// The radio needs a steady clock while it is up or changing state.
void holdFullSpeed(const bool hold) {
  holdsCpu.store(hold);
  if (hold) powerManager.setPowerSaving(false);
}

void log(const bool error, const char* format, va_list args) {
#ifdef ENABLE_SERIAL_LOG
  if (!error && LOG_LEVEL < 1) return;
  char line[160];
  vsnprintf(line, sizeof(line), format, args);
  logPrintf(error ? "ERR" : "INF", "BLE", "%s", line);
#else
  (void)error;
  (void)format;
  (void)args;
#endif
}

const bleturner::Host host{heap,          releaseCaches, deliver, yieldForRadio, fileTransferActive, restartIntoBook,
                           holdFullSpeed, log,           nullptr};
}  // namespace pageturner

constexpr char SLEEP_FRAME_FILE[] = "/.crosspoint/sleep_frame.bin";

static void saveSleepFrameBuffer() {
  HalFile file;
  if (!Storage.openFileForWrite("SLP", SLEEP_FRAME_FILE, file)) return;
  file.write(renderer.getFrameBuffer(), renderer.getBufferSize());
  file.close();
}

static bool loadSleepFrameBuffer() {
  HalFile file;
  if (!Storage.openFileForRead("SLP", SLEEP_FRAME_FILE, file)) return false;
  const size_t bufferSize = display.getBufferSize();
  const size_t bytesRead = file.read(display.getFrameBuffer(), bufferSize);
  file.close();
  if (bytesRead != bufferSize) {
    Storage.remove(SLEEP_FRAME_FILE);
    return false;
  }
  Storage.remove(SLEEP_FRAME_FILE);
  return true;
}

// Set while a sleep is in progress once its WiFi join has failed.
static bool sleepJoinFailed = false;

// The saved networks to try at sleep, best first, at most two. One saved
// network is tried directly. With several, a scan finds which are in range:
// the last-used one comes first, then the strongest. The scan costs a few
// seconds but avoids waiting out the join deadline on a network that is not there.
static std::vector<WifiCredential> pickSleepNetworks() {
  std::vector<WifiCredential> picked;
  if (WIFI_STORE.getCredentialCount() <= 1) {
    if (auto only = WIFI_STORE.getCredentialAt(0)) picked.push_back(std::move(*only));
    return picked;
  }
  const std::string last = WIFI_STORE.getLastConnectedSsid();
  std::vector<std::pair<int32_t, WifiCredential>> inRange;
  const int16_t found = WiFi.scanNetworks();
  for (int16_t i = 0; i < found; i++) {
    auto cred = WIFI_STORE.findCredential(WiFi.SSID(i).c_str());
    if (!cred) continue;
    // A network can be listed once per access point; keep its strongest entry.
    const int32_t rssi = cred->ssid == last ? INT32_MAX : WiFi.RSSI(i);
    const auto same = std::find_if(inRange.begin(), inRange.end(),
                                   [&](const auto& entry) { return entry.second.ssid == cred->ssid; });
    if (same == inRange.end()) {
      inRange.emplace_back(rssi, std::move(*cred));
    } else if (rssi > same->first) {
      same->first = rssi;
    }
  }
  WiFi.scanDelete();
  for (size_t i = 0; i < inRange.size() && i < 2; i++) {
    const auto best = std::max_element(inRange.begin(), inRange.end(),
                                       [](const auto& a, const auto& b) { return a.first < b.first; });
    picked.push_back(std::move(best->second));
    best->first = INT32_MIN;  // taken
  }
  return picked;
}

// Joins a saved network for work done on the way into sleep.
// Bounded by a 10-second deadline per network, two networks at most, and
// skipped below 20% battery; every reason
// for not connecting is logged, because sleep itself never reports a failure.
static bool joinWifiForSleep(const bool showPopup) {
  if (WiFi.status() == WL_CONNECTED) return true;
  // Plugin delivery and book sync both call this; a failed join is not repeated in the same sleep.
  if (sleepJoinFailed) return false;
  sleepJoinFailed = true;
  // A failed reading is not a low battery: only a known low level skips the join.
  uint16_t battery = 0;
  if (!powerManager.readBatteryPercentage(battery)) {
    LOG_INF("SLP", "Battery level unreadable; joining WiFi anyway");
  } else if (battery < 20) {
    LOG_INF("SLP", "Sleep WiFi join skipped: battery %u%% is below 20%%", battery);
    return false;
  }
  // Sleep can be the first WiFi use since boot or deep-sleep wake.
  WIFI_STORE.loadFromFile();
  if (showPopup) GUI.drawPopup(renderer, tr(STR_LOADING_POPUP));
  WiFi.mode(WIFI_STA);
  const std::vector<WifiCredential> networks = pickSleepNetworks();
  if (networks.empty()) {
    LOG_INF("SLP", "Sleep WiFi join skipped: no saved network in range");
    return false;
  }
  // A network can be in range and still refuse the join (changed password, weak
  // signal), so a second saved network gets one attempt.
  // Same preparation as the WiFi screen's connect: no SDK-stored network, a
  // clean station state after the scan, and the strongest access point of a
  // network that has several.
  WiFi.persistent(false);
  WiFi.setScanMethod(WIFI_ALL_CHANNEL_SCAN);
  WiFi.setSortMethod(WIFI_CONNECT_AP_BY_SIGNAL);
  for (const WifiCredential& network : networks) {
    LOG_INF("SLP", "Joining %s", network.ssid.c_str());
    WiFi.disconnect(true, true);
    delay(100);
    WiFi.begin(network.ssid.c_str(), network.password.c_str());
    const unsigned long joinDeadline = millis() + 10000;
    while (WiFi.status() != WL_CONNECTED && millis() < joinDeadline) {
      delay(100);
    }
    if (WiFi.status() == WL_CONNECTED) break;
    LOG_INF("SLP", "Join of %s timed out (status %d)", network.ssid.c_str(), static_cast<int>(WiFi.status()));
  }
  if (WiFi.status() != WL_CONNECTED) return false;
  // Modem sleep can stall requests for seconds; the radio is torn down right after this work.
  WiFi.setSleep(false);
  trustedtime::startSync();  // snap the clock floor while the network is up
  sleepJoinFailed = false;
  return true;
}

constexpr pluginevents::DrainLimits SLEEP_DRAIN_LIMITS{4, 15000};

// Plugin-event delivery on the way into deep sleep. sleep.enter is delivered
// now — over the live connection, or by bringing WiFi up when a plugin
// subscribes (e.g. fetching a fresh /sleep.bmp so THIS sleep shows it — the
// drain runs before goToSleep() renders the sleep screen). The connect path
// is skipped on low battery. After joining, the drain runs within
// SLEEP_DRAIN_LIMITS; blocking SDK DNS/TCP connect can exceed its deadline.
// A failed join or delivery keeps the previous image, and queued events retry
// on the next drain (at-least-once). The caller's WiFi shutdown tears the
// radio down either way. Deferrable events already queued (reader.exit) ride
// along in the same drain.
static void deliverSleepPluginEvents(const bool allowNetwork) {
  // Activity-owned state must be queued before sleep.enter and before this
  // same-sleep drain. The hook is idempotent with ordinary activity teardown.
  activityManager.prepareForSleep();

  // Sleeping straight out of a book is the common flow, but the reader's own
  // reader.exit only fires later, inside goToSleep() — after this drain. Carry
  // the book and progress on sleep.enter itself so a sync handler bound to it
  // pushes current progress on THIS connection, not the next one.
  pluginevents::Var vars[3];
  size_t varCount = 0;
  char percent[8];
  char endPercent[8];
  const ScreenshotInfo info = activityManager.getScreenshotInfo();
  if (info.readerType != ScreenshotInfo::ReaderType::None && !APP_STATE.openEpubPath.empty()) {
    snprintf(percent, sizeof(percent), "%d", info.progressPercent);
    snprintf(endPercent, sizeof(endPercent), "%d", info.endProgressPercent);
    vars[varCount++] = {"book", APP_STATE.openEpubPath.c_str()};
    vars[varCount++] = {"percent", percent};
    vars[varCount++] = {"end_percent", endPercent};
  }
  pluginevents::emit(pluginevents::Event::SleepEnter, vars, varCount);
  if (!allowNetwork) {
    LOG_INF("SLP", "Sleep events not delivered: network not allowed");
    return;
  }
  if (WiFi.status() == WL_CONNECTED) {
    pluginevents::drain(&renderer, 4, SLEEP_DRAIN_LIMITS);
    return;
  }
  // Any connect-flagged queued event justifies the join, not only
  // sleep.enter: reader.session is queued while reading and delivered on this
  // same sleep, and a progress-sync plugin usually subscribes to it alone.
  if (!pluginevents::wantsConnectAny()) {
    LOG_INF("SLP", "Sleep events not delivered: no queued event asks for a connection");
    return;
  }
  if (joinWifiForSleep(true)) pluginevents::drain(&renderer, 4, SLEEP_DRAIN_LIMITS);
}

// Sync On Sleep: syncs the book the reader was showing. Runs after the sleep
// screen is up, so the reader's memory is free and nothing is drawn afterwards.
static void syncBookOnSleep(const bool allowNetwork) {
  if (!syncEngine::sleepSyncPending()) return;
  if (!allowNetwork) {
    LOG_INF("SLP", "Sync on sleep skipped: network not allowed");
    return;
  }
#if FREEINK_DEVICE_PICCO
  // The USB charge strip redraws from the framebuffer, which the sync borrows.
  if (gpio.isUsbConnected()) {
    LOG_INF("SLP", "Sync on sleep skipped on USB power");
    return;
  }
#endif
  if (!joinWifiForSleep(false)) return;
  {
    RenderLock lock;
    GfxRenderer::FrameBufferLoan loan(renderer);
    if (!syncEngine::prepareSleepSync()) return;
  }
  // Other boards run the network without the render lock, as the manual sync does.
#if defined(CONFIG_IDF_TARGET_ESP32C3) && CONFIG_IDF_TARGET_ESP32C3
  RenderLock lock;
  GfxRenderer::FrameBufferLoan loan(renderer);
#endif
  syncEngine::syncOnSleep();
}

// Enter deep sleep mode
void enterDeepSleep(bool fromTimeout = false) {
  HalPowerManager::Lock powerLock;  // Ensure we are at normal CPU frequency for sleep preparation
  APP_STATE.lastSleepFromReader = activityManager.isReaderActivity();
  APP_STATE.flashcardResumePath.clear();

  // Light off first: plugin delivery and Sync On Sleep below can hold the device
  // awake for a long time. SETTINGS.frontlightOn keeps the preference for wake.
  Frontlight.setOn(false);

  // Sleep may end in a power-off (battery death, latch); persist the clock
  // floor now so a later cold boot resumes from it.
  trustedtime::note();

  // Stop Bluetooth before plugin delivery can start WiFi; a timeout defers delivery.
  deepSleepInProgress = true;
  const bool bluetoothStopped = bleturner::beforeSleep(2000);
  if (!bluetoothStopped) LOG_ERR("SLP", "Bluetooth did not stop; deferring sleep-event delivery");
  sleepJoinFailed = false;
  deliverSleepPluginEvents(bluetoothStopped);

  const bool isQuickResumeSleep =
      SETTINGS.sleepScreen == CrossPointSettings::SLEEP_SCREEN_MODE::QUICK_RESUME ||
      (fromTimeout &&
       SETTINGS.quickResumeSleepScreen == CrossPointSettings::QUICK_RESUME_SLEEP_SCREEN::QUICK_RESUME_AFTER_TIMEOUT);
  // Every sleep mode leaves a complete retained frame on the e-ink panel. Keep
  // it visible until the first useful reader or home paint replaces it.
  APP_STATE.showBootScreen = false;

  // Commit to sleeping before goToSleep() runs the outgoing activity's onExit():
  // a WiFi activity would otherwise silentRestart() here and reboot instead.
  deepSleepInProgress = true;
  activityManager.goToSleep(fromTimeout);

  // Persist only after the sleep screen has been rendered. Serializing state
  // while a reader is still alive fragments the heap immediately before the
  // large contiguous allocation required by PNGdec (custom PNG sleep images).
  APP_STATE.saveToFile();

  if (isQuickResumeSleep) {
    saveSleepFrameBuffer();
  } else if (Storage.exists(SLEEP_FRAME_FILE)) {
    // A stale Quick Resume frame must not replace the selected sleep screen during wake.
    Storage.remove(SLEEP_FRAME_FILE);
  }

  syncBookOnSleep(bluetoothStopped);

  // Tear down WiFi so the modem power domain isn't held alive across deep sleep.
  // Wake from deep sleep is effectively a chip reset, so no state needs to survive.
  if (WiFi.getMode() != WIFI_MODE_NULL) {
    WiFi.disconnect(true);
    WiFi.mode(WIFI_OFF);
  }

  halTiltSensor.deepSleep();
  display.deepSleep();
  Storage.prepareForDeepSleep();
  LOG_DBG("MAIN", "Entering deep sleep");

  powerManager.startDeepSleep(gpio);
}

void ensureSdFontLoaded() {
  if (Storage.ready()) {
    sdFontSystem.ensureLoaded(renderer);
  }
}

void setupDisplayAndFonts(bool seamless = false, bool loadReaderResources = true) {
#if !FREEINK_MCU_C3
  // C3 resolves its controller in HalGPIO::begin() before SPI claims the
  // display pins. X4 Pro skips that C3-only path, so probe here before
  // display.begin() selects and initializes its panel driver.
  static bool controllerResolved = false;
  if (!controllerResolved) {
    controllerResolved = true;
    if (freeink::applyXteinkDisplayController()) {
      LOG_DBG("MAIN", "Panel controller: UltraChip UC81xx variant detected");
    }
  }
#endif

  display.begin(seamless);
  {
    uint8_t levels[4];
    display.imageGrayLevels(levels);
    setPanelGrayLevels(levels);
  }
  renderer.begin();
  renderer.setDarkMode(SETTINGS.darkMode);
  activityManager.begin();
  LOG_DBG("MAIN", "Display initialized");

  // Initialize font decompressor for compressed reader fonts
  if (!fontDecompressor.init()) {
    LOG_ERR("MAIN", "Font decompressor init failed");
  }
  fontCacheManager.setFontDecompressor(&fontDecompressor);
  renderer.setFontCacheManager(&fontCacheManager);
  renderer.insertFont(BOOKERLY_14_FONT_ID, bookerly14FontFamily);
#if CPR_BUILTIN_SANS
  renderer.insertFont(NOTOSANS_14_FONT_ID, notosans14FontFamily);
#endif
#ifndef OMIT_FONTS
  renderer.insertFont(BOOKERLY_10_FONT_ID, bookerly10FontFamily);
  renderer.insertFont(BOOKERLY_12_FONT_ID, bookerly12FontFamily);
  renderer.insertFont(BOOKERLY_16_FONT_ID, bookerly16FontFamily);
  renderer.insertFont(BOOKERLY_18_FONT_ID, bookerly18FontFamily);
#if CPR_BUILTIN_SANS
  renderer.insertFont(NOTOSANS_10_FONT_ID, notosans10FontFamily);
  renderer.insertFont(NOTOSANS_12_FONT_ID, notosans12FontFamily);
  renderer.insertFont(NOTOSANS_16_FONT_ID, notosans16FontFamily);
  renderer.insertFont(NOTOSANS_18_FONT_ID, notosans18FontFamily);
#endif
#endif  // OMIT_FONTS
  refreshUiFontsForCurrentLanguage();

  // Register the resolver even on a network boot, so restoring the selected
  // font afterward works without another reboot. Defer its SD data until then.
  if (Storage.ready()) {
    sdFontSystem.begin(renderer, smallFontFamily, ui10FontFamily, ui12FontFamily, loadReaderResources);
  }

  LOG_DBG("MAIN", "Fonts setup");
}

void setup() {
  BoardConfig::holdPowerRails();

#ifdef ENABLE_SERIAL_LOG
#ifdef CROSSPOINT_WAIT_FOR_USB_SERIAL
  // Development builds preserve reliable early CDC logs; release builds let
  // enumeration proceed asynchronously so users do not pay this startup cost.
  delay(250);
#endif
  Serial.begin(115200);
#if LOG_SERIAL_HAS_TX_TIMEOUT
  logSerial.setTxTimeoutMs(1);  // This is a load-bearing 1. Do not modify.
#endif
#endif

  HalSystem::begin();
  // checkPanic() clears the watchdog capture marker after a successful SD
  // dump, so retain the boot classification for the later activity route.
  const bool rebootedFromPanic = HalSystem::isRebootFromPanic();

  // Read-and-clear so a panic later in setup() doesn't loop into silent reboot.
  // Bound the target range too — RTC_NOINIT memory is uninitialized on cold boot.
  const bool isSilentReboot = (silentRebootMagic == SILENT_REBOOT_MAGIC);
  const uint32_t snapshotTarget =
      (isSilentReboot && silentRebootTarget <= SILENT_REBOOT_TARGET_MAX) ? silentRebootTarget : 0;
  const bool silentRebootLightOn = isSilentReboot && (silentRebootPayload & SILENT_REBOOT_LIGHT_ON) != 0;
  KOReaderRecoveryRequest koReaderRecoveryRequest{};
  const bool hasKOReaderRecoveryRequest = KOReaderRecovery::consume(
      koReaderRebootRecord, isSilentReboot && snapshotTarget == SILENT_REBOOT_TARGET_KOREADER, koReaderRecoveryRequest);
  const bool suppressRestartPower = isSilentReboot && (silentRebootPayload & SILENT_REBOOT_SUPPRESS_POWER) != 0;
  silentRebootMagic = 0;
  silentRebootTarget = 0;
  silentRebootPayload = 0;

  gpio.begin();
  powerManager.begin();

  // The X4 Pro stock bootloader has app rollback enabled and the flashers write
  // the new slot as NEW. The Arduino core self-confirms when its sdkconfig has
  // rollback support; do it explicitly as well so a crash later in setup()
  // cannot roll the device back to the previous slot. No-op on the C3 boards.
  esp_ota_mark_app_valid_cancel_rollback();
  // Board TX-power ceiling. It can only be set once WiFi has started, so it is
  // applied on every STA/AP start rather than at each place that brings WiFi up.
  if (BoardConfig::ACTIVE.wifiMaxTxPower != 0) {
    const auto applyTxCap = [](arduino_event_id_t, arduino_event_info_t) {
      const esp_err_t err = esp_wifi_set_max_tx_power(static_cast<int8_t>(BoardConfig::ACTIVE.wifiMaxTxPower));
      if (err != ESP_OK) LOG_ERR("WIFI", "TX power cap failed: %d", err);
    };
    WiFi.onEvent(applyTxCap, ARDUINO_EVENT_WIFI_STA_START);
    WiFi.onEvent(applyTxCap, ARDUINO_EVENT_WIFI_AP_START);
  }

  const auto wakeupReason = gpio.getWakeupReason();
  // Sample the wake hold now — a click wake is released within milliseconds of
  // boot — but defer the sleep-or-boot decision until SETTINGS is loaded below:
  // click-to-wake is a setting, and an X4 battery power-off cuts all power, so
  // only SD state survives to the next boot.
  constexpr unsigned long WAKE_HOLD_MS = PowerButtonInput::LONG_PRESS_MS;
  const bool wakeHoldVerified =
      wakeupReason != HalGPIO::WakeupReason::PowerButton || gpio.verifyPowerButtonWakeup(WAKE_HOLD_MS);

  // X4 Pro and X4 Classic both map BTN_UP to GPIO0 — an ESP32-S3 boot strap — so
  // gate recovery on the non-strap Down key (GPIO7) to avoid a stuck-in-recovery loop.
  const auto recoveryButton = (BoardConfig::isX4Pro() || BoardConfig::isX4Classic()) ? MappedInputManager::Button::Down
                                                                                     : MappedInputManager::Button::Up;
  const bool recoveryFirmwareMode =
      wakeupReason == HalGPIO::WakeupReason::PowerButton && mappedInputManager.isPressed(recoveryButton);

  halTiltSensor.begin();
  halClock.begin();

  // Disable Arduino core's NVS auto-persist of Wi-Fi credentials. WifiSelectionActivity
  // always scans first and uses WifiCredentialStore (SD card JSON) as the source of
  // truth; the SDK's hidden nvs.net80211 copy must not auto-reconnect behind the user.
  WiFi.persistent(false);
  WiFi.mode(WIFI_OFF);

#if FREEINK_DEVICE_X4 || FREEINK_DEVICE_X3
  LOG_INF("MAIN", "Hardware detect: %s", gpio.deviceIsX3() ? "X3" : "X4");
#else
  LOG_INF("MAIN", "Device: %s", BoardConfig::ACTIVE.name);
#endif

  // SD Card Initialization
  // We need 6 open files concurrently when parsing a new chapter
  if (!Storage.begin()) {
    LOG_ERR("MAIN", "SD card initialization failed");
    setupDisplayAndFonts(isSilentReboot);
    activityManager.goToFullScreenMessage("SD card error", EpdFontFamily::BOLD);
    return;
  }
  // Stamp all SdFat creates/syncs with RTC time when available, else last Sync Day.
  TimeUtils::registerSdFatDateTimeCallback();

  HalSystem::checkPanic();
  BootRecovery::initialize();

  const auto logSkip = [](const char* message) { CPR_VCODEX_LOG_EVENT("BOOT", message); };

  // Touch boards default the reader menu to the toolbar overlay instead of the
  // full-screen list. Seeded before the load: the loader falls back to the
  // in-memory value only when the file carries no readerMenuStyle key, so a
  // user's saved choice (either style) still wins.
  if (gpio.hasTouch()) {
    SETTINGS.readerMenuStyle = CrossPointSettings::READER_MENU_TOOLBAR;
  }

  bool canPersistLanguageMigration = false;
  if (BootRecovery::shouldSkipSettings()) {
    logSkip("Skipping settings load due to recovery mode");
  } else {
    BootRecovery::enterStage(BootRecovery::BootStage::Settings);
    const bool settingsLoaded = SETTINGS.loadFromFile();
    // A failed read of an existing store must not be replaced with defaults
    // merely because the language migration needs to save its ISO code.
    canPersistLanguageMigration = settingsLoaded || (!Storage.exists("/.crosspoint/settings.json") &&
                                                     !Storage.exists("/.crosspoint/settings.json.tmp") &&
                                                     !Storage.exists("/.crosspoint/settings.bin"));
  }

  if (BootRecovery::shouldSkipLanguage()) {
    logSkip("Skipping language load due to recovery mode");
  } else {
    BootRecovery::enterStage(BootRecovery::BootStage::Language);
    if (SETTINGS.language < getLanguageCount()) {
      I18N.setLanguage(static_cast<Language>(SETTINGS.language));
    } else {
      I18N.loadSettings();
      SETTINGS.language = static_cast<uint8_t>(I18N.getLanguage());
      // Keep the legacy file intact. JSON's atomic save is the single source
      // of truth from now on, including an explicitly selected English.
      if (canPersistLanguageMigration && !SETTINGS.saveToFile()) {
        LOG_ERR("I18N", "Failed to persist language migration");
      }
    }
  }

  bool koReaderCredentialsLoaded = false;
  if (BootRecovery::shouldSkipKOReader()) {
    logSkip("Skipping KOReader credential load due to recovery mode");
  } else {
    BootRecovery::enterStage(BootRecovery::BootStage::KOReader);
    koReaderCredentialsLoaded = KOREADER_STORE.loadFromFile();
  }

  if (BootRecovery::shouldSkipOPDS()) {
    logSkip("Skipping OPDS store load due to recovery mode");
  } else {
    BootRecovery::enterStage(BootRecovery::BootStage::OPDS);
    OPDS_STORE.loadFromFile();
    OPDS_TOKENS.loadFromFile();
    LCP_PASSPHRASES.loadFromFile();
  }
  // Push the saved timezone's POSIX rule into the clock (migrating the legacy
  // UTC-offset setting on first boot after the update).
  timezones::applyToClock();

  BootRecovery::enterStage(BootRecovery::BootStage::UiTheme);
  UITheme::getInstance().reload();
  ButtonNavigator::setMappedInputManager(mappedInputManager);
  pluginevents::refreshSubscriptions();
  // Seed the system clock from the battery-backed RTC: on RTC boards it is the
  // only real clock across power-off, and time() is what plugin event
  // timestamps, TLS and file dates read. Placed before trustedtime::init(),
  // whose floor restore vetoes a lagging RTC and restores the floor instead.
  struct tm rtcLocal;
  if (halClock.localTime(rtcLocal)) {
    // localTime() renders the RTC's UTC epoch under the TZ rule applied above,
    // so mktime() inverts it exactly (tm_isdst included).
    trustedtime::adopt(static_cast<int64_t>(mktime(&rtcLocal)));
    LOG_INF("CLK", "RTC clock read: %04d-%02d-%02d %02d:%02d", rtcLocal.tm_year + 1900, rtcLocal.tm_mon + 1,
            rtcLocal.tm_mday, rtcLocal.tm_hour, rtcLocal.tm_min);
  }
  // Restore the monotonic clock floor before anything reads time() (event
  // timestamps, loan-expiry checks).
  trustedtime::init();
  bleturner::begin(pageturner::host, SETTINGS.ble);

  switch (wakeupReason) {
    case HalGPIO::WakeupReason::PowerButton:
      // With Short Power Button Press = Sleep, a single click wakes on any
      // device; otherwise the button must remain held for a long press.
      if (!wakeHoldVerified && SETTINGS.shortPwrBtn != CrossPointSettings::SHORT_PWRBTN::SLEEP) {
        LOG_DBG("MAIN", "Power-button wake not held for %lu ms, sleeping", WAKE_HOLD_MS);
        Storage.prepareForDeepSleep();
        powerManager.startDeepSleep(gpio);
      }
      break;
    case HalGPIO::WakeupReason::AfterUSBPower:
      // Most devices return to sleep after a USB-powered cold boot.
      LOG_DBG("MAIN", "Wakeup reason: After USB Power");
#if FREEINK_DEVICE_X4PRO || FREEINK_DEVICE_X4CLASSIC
      // X4 Pro must stay awake so USB Serial/JTAG remains available after leaving
      // USB Drive and reconnecting the cable. Sleeping here would strand it in a
      // USB-replug boot loop.
      break;
#else
      Storage.prepareForDeepSleep();
      powerManager.startDeepSleep(gpio);
      break;
#endif
    case HalGPIO::WakeupReason::AfterFlash:
      // After flashing, just proceed to boot
    case HalGPIO::WakeupReason::Other:
    default:
      break;
  }

  if (recoveryFirmwareMode) {
    LOG_INF("MAIN", "Recovery firmware mode (%s + POWER held at boot)",
            (BoardConfig::isX4Pro() || BoardConfig::isX4Classic()) ? "DOWN" : "UP");
  }

  LOG_DBG("MAIN", "Starting CrossPoint version %s", CROSSPOINT_VERSION);

  gpio.update();
  const bool manualSafeBoot = gpio.isPressed(HalGPIO::BTN_BACK);
  if (manualSafeBoot) {
    CPR_VCODEX_LOG_EVENT("BOOT", "Manual safe boot requested by holding Back during boot");
  }

  const bool skipStateLoad = manualSafeBoot || BootRecovery::shouldSkipState();
  const bool skipReadingStatsLoad = manualSafeBoot || BootRecovery::shouldSkipReadingStats();
  const bool skipRecentBooksLoad = manualSafeBoot || BootRecovery::shouldSkipRecentBooks();
  const bool skipFavoritesLoad = manualSafeBoot || BootRecovery::shouldSkipFavorites();
  const bool skipFlashcardsLoad = manualSafeBoot || BootRecovery::shouldSkipFlashcards();
  const bool skipAchievementsLoad = manualSafeBoot || BootRecovery::shouldSkipAchievements();
  const bool forceHomeBoot = manualSafeBoot || BootRecovery::shouldForceHome();
  const bool otaBoot = isSilentReboot && snapshotTarget == SILENT_REBOOT_TARGET_OTA && !forceHomeBoot &&
                       !recoveryFirmwareMode && !rebootedFromPanic;

  // App state is needed before the boot-presentation decision (showBootScreen).
  bool appStateLoaded = false;
  if (skipStateLoad) {
    logSkip("Skipping app state load due to recovery mode");
  } else {
    BootRecovery::enterStage(BootRecovery::BootStage::State);
    appStateLoaded = APP_STATE.loadFromFile();
  }
  const bool validManualSyncRecovery = appStateLoaded && KOReaderSyncRecovery::canResume(APP_STATE.koReaderSyncSession);
  const KOReaderProfile* koReaderRecoveryProfile = hasKOReaderRecoveryRequest && koReaderCredentialsLoaded
                                                       ? validatedKOReaderRecoveryProfile(koReaderRecoveryRequest)
                                                       : nullptr;
  const bool koReaderRecoveryBoot =
      koReaderRecoveryProfile && supportsKOReaderRecovery() && !forceHomeBoot && !recoveryFirmwareMode &&
      !rebootedFromPanic &&
      (koReaderRecoveryRequest.operation != KOReaderRecoveryOperation::ManualSync || validManualSyncRecovery);
  const bool isSleepWake = wakeupReason == HalGPIO::WakeupReason::PowerButton;
  const bool isPersistedSleepWake = isSleepWake && !skipStateLoad && !APP_STATE.showBootScreen;
  // Consume before opening the deck: a failed restore or a later reboot must
  // not keep re-entering flashcards. Recovery, Back and crash routing still win.
  std::string flashcardResumePath;
  if (isPersistedSleepWake && !skipFlashcardsLoad) flashcardResumePath = APP_STATE.flashcardResumePath;
  if (!APP_STATE.flashcardResumePath.empty()) {
    APP_STATE.flashcardResumePath.clear();
    APP_STATE.saveToFile();
  }
  // Restore the light only after accepting the wake, so rejected wakes stay dark.
  // Brightness and warmth are always restored. A normal wake starts with the
  // light off unless Restore Light on Wake is enabled; silent maintenance
  // reboots replay the live state captured at restart, so they neither go dark
  // nor light up against the user's wake preference. A slide switch bound to
  // the light decides it from its position instead.
  const bool restoreLightOn = isSilentReboot ? silentRebootLightOn
                              : slideSwitchOwnsLight()
                                  ? gpio.isToggleSwitchOn()
                                  : (SETTINGS.frontlightOn != 0 && SETTINGS.frontlightRestoreOnWake != 0);
  Frontlight.begin(SETTINGS.frontlightBrightness, SETTINGS.frontlightWarmth, restoreLightOn);
  // No light to toggle: drop the action so single clicks do not wait for a double click.
  if (!Frontlight.present() && SETTINGS.doublePwrBtn == CrossPointSettings::PWR_FRONTLIGHT) {
    SETTINGS.doublePwrBtn = CrossPointSettings::IGNORE;
  }

  // Apply a switch moved during sleep before the first paint, so the wake
  // screen does not draw in the old night mode and then repaint.
  handleSlideSwitch();

  // Resolve the single boot-presentation decision. Skipping the splash also
  // skips the panel-clearing pass and the X3 initial-full-sync arming (see
  // HalDisplay::begin), so the first paint is FAST_REFRESH (~500ms) over the
  // retained frame and input dispatches against a visible UI.
  // Only a verified deep-sleep wake may use the one-shot persisted flag.
  // Otherwise a stale flag could suppress the splash on a cold boot.
  const BootResume resume = isSilentReboot         ? BootResume::Silent
                            : isPersistedSleepWake ? BootResume::SplashlessWake
                                                   : BootResume::Splash;
  bool allowFastInitialReaderRefresh = false;
  bool cleanInitialHome = false;

  BootRecovery::enterStage(BootRecovery::BootStage::DisplayAndFonts);
  // Fresh network boots need UI fonts but no SD reader fonts. Normal exits
  // restore reader resources or restart Home.
  setupDisplayAndFonts(resume != BootResume::Splash, !otaBoot && !koReaderRecoveryBoot);

  // Firmware-side equivalent of FreeInk SDK 6644bf2: a sunlight-fading
  // refresh powers the X4 panel down afterwards, but its first paint after a
  // splashless wake still needs a non-differential waveform to replace the
  // retained sleep image. The next displayBuffer consumes this one-shot; if a
  // loading icon is drawn below, that HALF refresh consumes it harmlessly.
  if (resume == BootResume::SplashlessWake && gpio.deviceIsX4()) {
    renderer.requestNextRefresh(HalDisplay::HALF_REFRESH);
  }

  switch (resume) {
    case BootResume::Silent:
      // Splash skipped: the routing block below picks the target activity; the
      // panel keeps showing the pre-reboot popup until that first paint lands.
      break;
    case BootResume::SplashlessWake:
      // One-shot flag: re-arm the splash for the next ordinary boot. Save
      // before any painting so a hang in the blocking paint path can't strand
      // us in a splashless-with-no-frame loop on the next boot.
      APP_STATE.showBootScreen = true;
      APP_STATE.saveToFile();
      if (Storage.exists(SLEEP_FRAME_FILE) && loadSleepFrameBuffer()) {
        if (gpio.deviceIsX3()) {
          // begin() clears the X3 controller RAM, so restore the saved frame as
          // the baseline for the first reader paint without refreshing the panel.
          renderer.cleanupGrayscaleWithFrameBuffer();
          allowFastInitialReaderRefresh = true;
        }
      } else {
        // With the fading fix the X3 wake refresh is not promoted to HALF, and
        // controller RAM is white; clean the retained sleep image on the first Home paint.
        cleanInitialHome = true;
      }
      break;
    case BootResume::Splash:
      activityManager.goToBoot();
      break;
  }

  if (skipReadingStatsLoad) {
    logSkip("Skipping reading stats load due to recovery mode");
    READING_STATS.markLoadSkippedForRecovery();
  } else {
    BootRecovery::enterStage(BootRecovery::BootStage::ReadingStats);
    if (READING_STATS.loadFromFile()) {
      READING_STATS.createDueAutoBackup();
    }
  }

  if (skipRecentBooksLoad) {
    logSkip("Skipping recent books load due to recovery mode");
  } else {
    BootRecovery::enterStage(BootRecovery::BootStage::RecentBooks);
    RECENT_BOOKS.loadFromFile();
  }

  if (skipFavoritesLoad) {
    logSkip("Skipping favorites load due to recovery mode");
  } else {
    BootRecovery::enterStage(BootRecovery::BootStage::Favorites);
    FAVORITES.loadFromFile();
  }

  if (skipFlashcardsLoad) {
    logSkip("Skipping flashcards load due to recovery mode");
  } else {
    BootRecovery::enterStage(BootRecovery::BootStage::Flashcards);
    FLASHCARDS.loadFromFile();
  }

  if (skipAchievementsLoad) {
    logSkip("Skipping achievements load due to recovery mode");
  } else {
    BootRecovery::enterStage(BootRecovery::BootStage::Achievements);
    ACHIEVEMENTS.loadFromFile();
  }

  if (halClock.isAvailable() && SETTINGS.clockHasBeenSynced) {
    TimeUtils::applySystemClockFromRtc(true);
  }

  const bool countUsefulStart = !isSilentReboot && !forceHomeBoot &&
                                wakeupReason != HalGPIO::WakeupReason::AfterUSBPower &&
                                wakeupReason != HalGPIO::WakeupReason::AfterFlash;
  const uint8_t syncDayReminderThreshold = SETTINGS.getEffectiveSyncDayReminderStartThreshold();
  BootRecovery::enterStage(BootRecovery::BootStage::RouteDecision);

  // Output polarity is resolved per render by ActivityManager (night mode
  // inverts only the reading surfaces), so nothing to restore here.

  const bool isSharedBackPower = (BoardConfig::ACTIVE.input.back == BoardConfig::ACTIVE.input.power &&
                                  BoardConfig::ACTIVE.input.back != BoardConfig::PIN_UNASSIGNED);
  if (recoveryFirmwareMode) {
    // Skip normal home/reader routing and keep recovery self-contained: Back
    // cannot escape the firmware picker while recoveryMode is true.
    activityManager.replaceActivity(
        std::make_unique<SdFirmwareUpdateActivity>(renderer, mappedInputManager, /*recoveryMode=*/true));
  } else if (rebootedFromPanic && !forceHomeBoot) {
    // If we rebooted from a panic, go to crash report screen to show the panic info
    activityManager.goToCrashReport();
  } else if (otaBoot) {
    activityManager.replaceActivity(std::make_unique<OtaUpdateActivity>(renderer, mappedInputManager));
  } else if (koReaderRecoveryBoot) {
    if (koReaderRecoveryRequest.operation == KOReaderRecoveryOperation::ManualSync) {
      auto activity = KOReaderSyncActivity::resumeAfterMemoryRecovery(renderer, mappedInputManager);
      if (activity)
        activityManager.replaceActivity(std::move(activity));
      else
        activityManager.goHome();
    } else {
      const auto mode = koReaderRecoveryRequest.operation == KOReaderRecoveryOperation::Register
                            ? KOReaderAuthActivity::Mode::SIGN_UP
                            : KOReaderAuthActivity::Mode::AUTHENTICATE;
      auto activity = makeUniqueNoThrow<KOReaderAuthActivity>(
          renderer, mappedInputManager, mode, *koReaderRecoveryProfile, koReaderRecoveryRequest.profileIndex, true);
      if (activity)
        activityManager.replaceActivity(std::move(activity));
      else
        activityManager.goHome();
    }
  } else if (resume == BootResume::Silent && snapshotTarget == SILENT_REBOOT_TARGET_READER &&
             !APP_STATE.openEpubPath.empty()) {
    activityManager.goToReader(APP_STATE.openEpubPath);
  } else if (resume == BootResume::Silent && snapshotTarget == SILENT_REBOOT_TARGET_JOIN_NETWORK) {
    // Rebooted on the way *into* File Transfer > Join Network for a fresh heap;
    // resume that flow directly instead of landing on home.
    activityManager.goToJoinNetwork();
  } else if (resume == BootResume::Silent && snapshotTarget == SILENT_REBOOT_TARGET_SETTINGS) {
    // Back out of the WiFi rows and the user is in Settings, not on Home.
    activityManager.goToSettings();
  } else if (resume == BootResume::Silent) {
    // target == home (or reader with no open book): land on home — don't fall
    // through to the sleep-wake "resume reader" logic, which fires on stale
    // openEpubPath + lastSleepFromReader from a prior session.
    activityManager.goHome();
  } else if (!forceHomeBoot && !flashcardResumePath.empty() &&
             !mappedInputManager.isPressed(MappedInputManager::Button::Back)) {
    if (countUsefulStart) {
      APP_STATE.recordUsefulStart(syncDayReminderThreshold);
      APP_STATE.saveToFile();
    }
    auto flashcards =
        makeUniqueNoThrow<FlashcardsAppActivity>(renderer, mappedInputManager, std::move(flashcardResumePath));
    if (flashcards) {
      activityManager.replaceActivity(std::move(flashcards));
    } else {
      LOG_ERR("MAIN", "OOM: flashcard wake activity");
      activityManager.goHome(HomeMenuItem::NONE, cleanInitialHome);
    }
  } else {
    // Boot to home screen if no book is open, last sleep was not from reader, back button is held, or reader activity
    // crashed (indicated by readerActivityLoadCount > 0)
    const bool bootToHome = forceHomeBoot || APP_STATE.openEpubPath.empty() || !APP_STATE.lastSleepFromReader ||
                            (!isSharedBackPower && mappedInputManager.isPressed(MappedInputManager::Button::Back)) ||
                            APP_STATE.readerActivityLoadCount > 0;

    if (bootToHome) {
      if (countUsefulStart) {
        APP_STATE.recordUsefulStart(syncDayReminderThreshold);
        APP_STATE.saveToFile();
      }
      activityManager.goHome(HomeMenuItem::NONE, cleanInitialHome);
    } else {
      // Clear app state to avoid getting into a boot loop if the epub doesn't load
      const auto path = APP_STATE.openEpubPath;
      APP_STATE.openEpubPath = "";
      APP_STATE.readerActivityLoadCount++;
      if (countUsefulStart) {
        APP_STATE.recordUsefulStart(syncDayReminderThreshold);
      }
      APP_STATE.saveToFile();
      activityManager.goToReader(path, allowFastInitialReaderRefresh);
    }
  }

  BootRecovery::markBootCompleted();

  if (resume == BootResume::Silent) {
    // Wait for the first paint before dispatching input. A boot-time
    // confirm edge could otherwise open the most recent book before Home is visible.
    activityManager.requestUpdateAndWait();
    // Absorb any button held at this point into currentState as a non-edge:
    // two gpio.update() calls separated by > InputManager's 5ms debounce
    // transition the held bit through lastDebounceTime into currentState
    // without setting pressedEvents, so the first loop()'s own gpio.update()
    // sees state == currentState and emits nothing.
    gpio.update();
    delay(10);
    gpio.update();
  }

  mappedInputManager.beginPowerInput(!isSilentReboot || suppressRestartPower, mappedInputManager.isPowerHeld());
  allowSleepAt = millis() + (isSilentReboot ? 0 : 2000);
}

#ifdef CROSSPOINT_SERIAL_TEST_HOOKS
static bool parseSerialNumber(const char* start, const char* end, long& value) {
  char* next;
  errno = 0;
  value = strtol(start, &next, 10);
  return next != start && next == end && errno != ERANGE && value >= 0;
}
#endif

void loop() {
  static unsigned long maxLoopDuration = 0;
  const unsigned long loopStartTime = millis();
#ifdef ENABLE_SERIAL_LOG
  static unsigned long lastMemPrint = 0;
#endif

  gpio.setSharedConfirmPowerShortPressEmitsPower(SETTINGS.shortPwrBtn == CrossPointSettings::SHORT_PWRBTN::SLEEP);
  mappedInputManager.update();
  mappedInputManager.applyReaderSideButtons();  // Fork: src/fork/ReaderSideButtons

#if FREEINK_CAP_TOUCH
  // Fork safety net for boards that end Wi-Fi sessions without a reboot: stats
  // still released once Wi-Fi is off means some exit path skipped the reload.
  if (BoardConfig::hasTouch() && READING_STATS.isReleasedForNetwork() && WiFi.getMode() == WIFI_MODE_NULL) {
    NetworkMemory::restoreAfterNetwork(renderer, "MAIN", "released-without-wifi", true);
  }
#endif

  // Bluetooth page turner, before the USB drive's early return: a card handed to USB stops the radio
  // before anything else.
  bleturner::Scene scene{};
  // Home counts only for builds whose radio may start there (the S3 profile, RadioPolicy.h).
  const bool homeShown = activityManager.isForegroundHomeShown();
  const bool remoteContext = activityManager.isRemoteReaderContext();
  scene.where = remoteContext ? bleturner::Where::Reader
                : homeShown   ? bleturner::Where::Home
                              : bleturner::Where::Elsewhere;
  scene.visit = activityManager.visit();
  scene.pageShown = homeShown || remoteContext;
  scene.storageBusy = activityManager.requiresExclusiveStorageLoop();
  scene.wifiOn = WiFi.getMode() != WIFI_MODE_NULL;
  bool remoteActed = bleturner::tick(scene);

  if (activityManager.requiresExclusiveStorageLoop()) {
    // USB Drive handed the raw SD card to the host. Do not run screenshots,
    // sleep, shortcuts, or normal navigation while its filesystem is detached.
    activityManager.loop();
    if (gpio.wasAnyPressed() || gpio.wasAnyReleased() || gpio.wasTouchActivity() || remoteActed) {
      lastInputTime = millis();
    }
    idleDisplayWhileAwake();
    if (activityManager.preventAutoSleep()) {
      powerManager.setPowerSaving(false);
      delay(10);
    } else {
      // No host is active, so a slower loop is safe. The activity itself times
      // out the raw-storage handoff rather than entering deep sleep detached.
      powerManager.setPowerSaving(true);
      delay(50);
    }
    return;
  }

  // After the exclusive-storage return: it saves settings to the SD card.
  handleSlideSwitch();
  halTiltSensor.update(SETTINGS.tiltPageTurn, SETTINGS.orientation, activityManager.isReaderActivity());

  // Under the render lock, so a step never overlaps the themes' gauge reads.
  static bool gaugeCapacityPending = true;
  if (gaugeCapacityPending) {
    RenderLock lock(RenderLock::Mode::Try);
    if (lock.ownsLock()) gaugeCapacityPending = BatteryMonitor::loadDesignCapacity();
  }

  renderer.setFadingFix(SETTINGS.fadingFix && CrossPointSettings::fadingFixSupported());
  renderer.setDarkMode(SETTINGS.darkMode);
  renderer.setTextDarkness(SETTINGS.textDarkness);

#ifdef ENABLE_SERIAL_LOG
  if (Serial && millis() - lastMemPrint >= 10000) {
#if defined(BOARD_HAS_PSRAM)
    LOG_INF("MEM", "Free: %d bytes, Total: %d bytes, Min Free: %d bytes, MaxAlloc: %d bytes, PSRAM free: %u bytes",
            ESP.getFreeHeap(), ESP.getHeapSize(), ESP.getMinFreeHeap(), ESP.getMaxAllocHeap(),
            static_cast<unsigned>(ESP.getFreePsram()));
#else
    LOG_INF("MEM", "Free: %d bytes, Total: %d bytes, Min Free: %d bytes, MaxAlloc: %d bytes", ESP.getFreeHeap(),
            ESP.getHeapSize(), ESP.getMinFreeHeap(), ESP.getMaxAllocHeap());
#endif
    lastMemPrint = millis();
  }

  // Handle incoming serial commands,
  // nb: we use logSerial from logging to avoid deprecation warnings
  if (logSerial.available() > 0) {
    String line = logSerial.readStringUntil('\n');
    if (line.startsWith("CMD:")) {
      String cmd = line.substring(4);
      cmd.trim();
      if (cmd == "SCREENSHOT") {
        const uint32_t bufferSize = display.getBufferSize();
        logSerial.printf("SCREENSHOT_START:%d\n", bufferSize);
        uint8_t* buf = display.getFrameBuffer();
        logSerial.write(buf, bufferSize);
        logSerial.printf("SCREENSHOT_END\n");
#ifdef CROSSPOINT_SERIAL_TEST_HOOKS
      } else if (cmd.startsWith("KEY ")) {
        // CMD:KEY CONFIRM|BACK|HOME|NEXT|PREV: one click, as from a page turner.
        String key = cmd.substring(4);
        key.trim();
        key.toUpperCase();
        const RemoteButton button = key == "CONFIRM" ? RemoteButton::Confirm
                                    : key == "BACK"  ? RemoteButton::Back
                                    : key == "HOME"  ? RemoteButton::Home
                                    : key == "NEXT"  ? RemoteButton::Next
                                    : key == "PREV"  ? RemoteButton::Previous
                                                     : RemoteButton::None;
        const bool accepted = mappedInputManager.injectRemoteClick(button);
        remoteActed |= accepted;
        logSerial.print(accepted ? "KEY_OK\n" : "KEY_ERR\n");
      } else if (cmd == "LIGHT" || cmd.startsWith("LIGHT ")) {
        // CMD:LIGHT percent: frontlight brightness, 0 = off. Not saved.
        long percent;
        if (Frontlight.present() && parseSerialNumber(cmd.c_str() + 5, cmd.c_str() + cmd.length(), percent) &&
            percent <= 100) {
          if (percent > 0) Frontlight.setBrightness(static_cast<uint8_t>(percent));
          Frontlight.setOn(percent > 0);
          logSerial.print("LIGHT_OK\n");
        } else {
          logSerial.print("LIGHT_ERR\n");
        }
      } else if (cmd == "TAP" || cmd.startsWith("TAP ")) {
        // CMD:TAP fx fy [ms]: touch at a fraction (0..1) of the screen as it is shown, from the
        // top left, held ms milliseconds (default: lifted on the next loop pass).
        float fx = -1.0f;
        float fy = -1.0f;
        long holdMs = 0;
        int afterX = 0, afterY = 0;
        const char* args = cmd.c_str() + 3;
        const char* end = cmd.c_str() + cmd.length();
        if (sscanf(args, "%f%n %f%n", &fx, &afterX, &fy, &afterY) == 2 &&
            isspace(static_cast<unsigned char>(args[afterX])) && fx >= 0 && fx <= 1 && fy >= 0 && fy <= 1 &&
            (args + afterY == end ||
             (isspace(static_cast<unsigned char>(args[afterY])) && parseSerialNumber(args + afterY, end, holdMs)))) {
          // Inverse of GfxRenderer::tapToLogical's orientation mapping.
          float nx = fx;
          float ny = fy;
          switch (renderer.getOrientation()) {
            case GfxRenderer::Portrait:
              nx = fy;
              ny = 1.0f - fx;
              break;
            case GfxRenderer::PortraitInverted:
              nx = 1.0f - fy;
              ny = fx;
              break;
            case GfxRenderer::LandscapeClockwise:
              nx = 1.0f - fx;
              ny = 1.0f - fy;
              break;
            default:
              break;
          }
          logSerial.print(gpio.injectTap(nx, ny, holdMs) ? "TAP_OK\n" : "TAP_ERR\n");
        } else {
          logSerial.print("TAP_ERR\n");
        }
      } else if (cmd.startsWith("WIFI:")) {
        const String rest = cmd.substring(5);
        const int sep = rest.indexOf(':');
        if (sep < 0) {
          LOG_ERR("DEBUGHOOK", "Usage: CMD:WIFI:<ssid>:<password>");
        } else {
          const String ssid = rest.substring(0, sep);
          const String password = rest.substring(sep + 1);
          LOG_INF("DEBUGHOOK", "Connecting to WiFi SSID '%s'", ssid.c_str());
          powerManager.setPowerSaving(false);  // avoid WiFi init during clock-scaled low-power mode
          WiFi.mode(WIFI_STA);
          WiFi.begin(ssid.c_str(), password.c_str());
          debugWifiConnecting = true;
          debugWifiStartedAt = millis();
        }
#endif
      }
    }
  }
#endif

  // Debug hook: poll WiFi connection state and start the web server once
  // joined, then pump handleClient() every loop tick.
  if (debugWifiConnecting) {
    if (WiFi.status() == WL_CONNECTED) {
      debugWifiConnecting = false;
      LOG_INF("DEBUGHOOK", "WiFi connected, IP=%s", WiFi.localIP().toString().c_str());
      debugWebServer.reset(new CrossPointWebServer());
      debugWebServer->begin(renderer);
      LOG_INF("DEBUGHOOK", "Web server running: %d", debugWebServer->isRunning());
    } else if (millis() - debugWifiStartedAt > kWifiDebugConnectTimeoutMs) {
      // Invalid credentials must not hold the device awake indefinitely.
      debugWifiConnecting = false;
      WiFi.mode(WIFI_OFF);
      LOG_ERR("DEBUGHOOK", "WiFi connect timed out after %lu ms", kWifiDebugConnectTimeoutMs);
    } else {
      static unsigned long lastWifiLog = 0;
      if (millis() - lastWifiLog > 2000) {
        lastWifiLog = millis();
        LOG_DBG("DEBUGHOOK", "WiFi status: %d", WiFi.status());
      }
    }
  }
  if (debugWebServer && debugWebServer->isRunning()) {
    // Mirror CrossPointWebServerActivity::loop()'s watchdog-safe burst
    // handling so this debug hook doesn't trip the watchdog on its own.
    resetTaskWatchdogIfSubscribed();
    for (int i = 0; i < 500 && debugWebServer->isRunning(); i++) {
      debugWebServer->handleClient();
      if ((i & 0x1F) == 0x1F) resetTaskWatchdogIfSubscribed();
      if ((i & 0x3F) == 0x3F) yield();
    }
  }

  // Check for any user activity (button press or release) or active background work
  static unsigned long lastActivityTime = millis();
  const bool userInput = gpio.wasAnyPressed() || gpio.wasAnyReleased() || gpio.wasTouchActivity() ||
                         halTiltSensor.hadActivity() || remoteActed;
  if (userInput) lastInputTime = millis();
  idleDisplayWhileAwake();
  if (userInput || activityManager.preventAutoSleep() || debugWifiConnecting ||
      (debugWebServer && debugWebServer->isRunning())) {
    lastActivityTime = millis();         // Reset inactivity timer
    powerManager.setPowerSaving(false);  // Restore normal CPU frequency on user activity
    if (gpio.wasAnyPressed() || gpio.wasAnyReleased() || gpio.wasTouchActivity()) perflog::markInput();
  }

  static bool screenshotButtonsReleased = true;
  static bool screenshotComboActive = false;
  if (gpio.isPressed(HalGPIO::BTN_POWER) && gpio.isPressed(HalGPIO::BTN_DOWN)) {
    mappedInputManager.resetPowerButtonInput();
    screenshotComboActive = true;
    if (screenshotButtonsReleased) {
      screenshotButtonsReleased = false;
      mappedInputManager.consumePowerGesture();
      {
        RenderLock lock;
        ScreenshotUtil::takeScreenshot(renderer);
      }
    }
    return;
  }
  if (screenshotComboActive) {
    mappedInputManager.resetPowerButtonInput();
    if (gpio.isPressed(HalGPIO::BTN_POWER)) return;
    if (gpio.wasReleased(HalGPIO::BTN_POWER)) {
      screenshotButtonsReleased = true;
      screenshotComboActive = false;
      return;
    }
    screenshotButtonsReleased = true;
    screenshotComboActive = false;
  }

  if (mappedInputManager.wasPowerReleaseConsumed()) {
    mappedInputManager.resetPowerButtonInput();
    if (!mappedInputManager.powerSleepRequested()) return;
  }

  // Power clicks (CrossPoint's classifier): a single or double click whose
  // action is Sleep.
  if (mappedInputManager.powerSleepClick()) {
    enterDeepSleep();
    return;
  }
  const bool powerDoubleClickEnabled =
      CrossPointSettings::hasPowerDoubleClick() && SETTINGS.doublePwrBtn != CrossPointSettings::IGNORE;
  // Fork: a long hold can open reading statistics instead of sleeping.
  const bool powerStatsShortcut = SETTINGS.longPwrBtn == CrossPointSettings::LONG_PWR_READING_STATS;

  const unsigned long sleepTimeoutMs = SETTINGS.getSleepTimeoutMs();
  if (sleepTimeoutMs > 0 && millis() - lastActivityTime >= sleepTimeoutMs) {
    LOG_DBG("SLP", "Auto-sleep triggered after %lu ms of inactivity", sleepTimeoutMs);
    enterDeepSleep(true);
    // This should never be hit as `enterDeepSleep` calls esp_deep_sleep_start
    return;
  }

  // With a double-click action and SLEEP, a press still within the click window is a
  // double-click candidate — let it be released and evaluated above instead
  // of sleeping on button-down.
  const bool awaitingClickWindow = powerDoubleClickEnabled &&
                                   SETTINGS.shortPwrBtn == CrossPointSettings::SHORT_PWRBTN::SLEEP &&
                                   gpio.getPowerButtonHeldTime() <= PowerButtonClickInput::MAX_CLICK_HOLD_MS;

  // PowerButtonInput keeps a hold that woke the device from counting until it is released.
  if (!awaitingClickWindow && millis() >= allowSleepAt && mappedInputManager.powerSleepRequested()) {
    // If the screenshot combination is potentially being pressed, don't sleep
    if (gpio.isPressed(HalGPIO::BTN_DOWN)) {
      return;
    }
    if (powerStatsShortcut) {
      // Fires once per hold; the release is consumed.
      mappedInputManager.consumePowerGesture();
      LOG_DBG("MAIN", "Power hold: reading statistics");
      activityManager.openReadingStatsShortcut();
      activityManager.loop();
      return;
    }
    LOG_DBG("MAIN", "Power button held %lums, sleeping", gpio.getPowerButtonHeldTime());
    enterDeepSleep();
    // This should never be hit as `enterDeepSleep` calls esp_deep_sleep_start
    return;
  }

  // A completed long hold stays consumed even when sleep is temporarily blocked.
  if (mappedInputManager.wasPowerReleaseConsumed()) return;

  // With a custom hold action, short-click Sleep waits for release so the hold
  // can reach its threshold. With a double-click action the classifier above
  // decides instead.
  if (powerStatsShortcut && !powerDoubleClickEnabled &&
      SETTINGS.shortPwrBtn == CrossPointSettings::SHORT_PWRBTN::SLEEP && millis() >= allowSleepAt &&
      mappedInputManager.wasPowerSingleClick()) {
    enterDeepSleep();
    return;
  }

  // Refresh screen when power button is short-pressed with FORCE_REFRESH setting.
  if (mappedInputManager.homeButtonAction() == HomeButtonAction::ToggleFrontlight) {
    toggleFrontlight();
  }
  if (mappedInputManager.homeButtonAction() == HomeButtonAction::Refresh ||
      (SETTINGS.shortPwrBtn == CrossPointSettings::SHORT_PWRBTN::FORCE_REFRESH &&
       mappedInputManager.wasPowerSingleClick())) {
    LOG_DBG("MAIN", "Manual screen refresh triggered");
    if (!activityManager.handleForcedRefresh()) {
      RenderLock lock;
      renderer.displayBuffer(HalDisplay::HALF_REFRESH);
    }
  }

  // Refresh the battery icon when USB is plugged or unplugged.
  // Placed after sleep guards so we never queue a render that won't be processed.
  // Not while reading: there a repaint is a full page re-render (visible
  // flash, the AA pass re-running, and a frontlight dip under the refresh
  // load); the reader's status bar picks the charging state up on the next
  // page turn instead.
  if (gpio.wasUsbStateChanged() && !activityManager.isReaderActivity()) {
    activityManager.requestUpdate();
  }

  const unsigned long activityStartTime = millis();
  activityManager.loop();
  perflogwriter::tick(lastActivityTime);  // Fork diagnostic; idle unless Timing Log is on
  TimeUtils::tickSystemClockFromRtc();
  const unsigned long activityDuration = millis() - activityStartTime;
  // Time blocked in the activity (e.g. a synchronous download) is not idle
  // time, so it is not counted toward auto-sleep.
  lastActivityTime += activityDuration;

  const unsigned long loopDuration = millis() - loopStartTime;
  if (loopDuration > maxLoopDuration) {
    maxLoopDuration = loopDuration;
    if (maxLoopDuration > 50) {
      LOG_DBG("LOOP", "New max loop duration: %lu ms (activity: %lu ms)", maxLoopDuration, activityDuration);
    }
  }

  bool skipLoopDelay = false;
  {
    RenderLock lock(RenderLock::Mode::Try);
    if (!lock.ownsLock()) {
      // Let rendering advance without treating lock contention as idle.
      delay(10);
      return;
    }
    skipLoopDelay = activityManager.skipLoopDelay();
  }

  // Add delay at the end of the loop to prevent tight spinning
  // When an activity requests skip loop delay (e.g., webserver running), use yield() for faster response
  // Otherwise, use longer delay to save power
  if (skipLoopDelay) {
    powerManager.setPowerSaving(false);  // Make sure we're at full performance when skipLoopDelay is requested
    yield();                             // Give FreeRTOS a chance to run tasks, but return immediately
  } else {
    if (millis() - lastActivityTime >= HalPowerManager::IDLE_POWER_SAVING_MS && !pageturner::holdsCpu.load()) {
      // If we've been inactive for a while, increase the delay to save power
      powerManager.setPowerSaving(true);  // Lower CPU frequency after extended inactivity
      // Sleep in short slices and wake the poll as soon as a button contact closes
      // or the touch controller reports a contact.
      // InputManager commits a press only when two consecutive polls agree, so a
      // press shorter than one 50 ms sleep could land in a single sample and be lost.
      const unsigned long idleStart = millis();
      while (millis() - idleStart < 50) {
        delay(10);
        if (gpio.rawInputActive() || gpio.consumeTouchEdge()) break;
      }
    } else {
      // Short delay to prevent tight loop while still being responsive
      delay(10);
    }
  }
}
