#include "SleepPreviewActivity.h"

#include <Bitmap.h>
#include <FsHelpers.h>
#include <GfxRenderer.h>
#include <HalStorage.h>
#include <I18n.h>

#include <algorithm>
#include <cmath>
#include <cstring>
#include <string>

#include "CrossPointSettings.h"
#include "components/UITheme.h"
#include "fontIds.h"
#include "util/HeaderDateUtils.h"
#include "util/PngSleepRenderer.h"
#include "util/SleepImageUtils.h"

namespace {
void drawPreviewBitmap(GfxRenderer& renderer, const Rect& contentRect, Bitmap& bitmap) {
  int x;
  int y;

  if (bitmap.getWidth() > contentRect.width || bitmap.getHeight() > contentRect.height) {
    float ratio = static_cast<float>(bitmap.getWidth()) / static_cast<float>(bitmap.getHeight());
    const float rectRatio = static_cast<float>(contentRect.width) / static_cast<float>(contentRect.height);

    if (ratio > rectRatio) {
      x = contentRect.x;
      y = contentRect.y +
          std::round((static_cast<float>(contentRect.height) - static_cast<float>(contentRect.width) / ratio) / 2.0f);
    } else {
      x = contentRect.x +
          std::round((static_cast<float>(contentRect.width) - static_cast<float>(contentRect.height) * ratio) / 2.0f);
      y = contentRect.y;
    }

    renderer.drawBitmap(bitmap, x, y, contentRect.width, contentRect.height, 0, 0);
    return;
  }

  x = contentRect.x + (contentRect.width - bitmap.getWidth()) / 2;
  y = contentRect.y + (contentRect.height - bitmap.getHeight()) / 2;
  renderer.drawBitmap(bitmap, x, y, bitmap.getWidth(), bitmap.getHeight(), 0, 0);
}

bool drawPreviewPng(GfxRenderer& renderer, const Rect& contentRect, const std::string& imagePath) {
  return PngSleepRenderer::drawTransparentPng(imagePath, renderer, contentRect.x, contentRect.y, contentRect.width,
                                              contentRect.height);
}

void drawPreviewFrame(GfxRenderer& renderer, const std::string& directoryLabel, const std::string& subtitle,
                      const char* btn1, const char* btn2, const char* btn3, const char* btn4) {
  renderer.clearScreen();
  HeaderDateUtils::drawHeaderWithDate(renderer, directoryLabel.c_str(), subtitle.empty() ? nullptr : subtitle.c_str());
  GUI.drawButtonHints(renderer, btn1, btn2, btn3, btn4);
}
}  // namespace

void SleepPreviewActivity::onEnter() {
  Activity::onEnter();
  selectedIndex = 0;
  loadImages();
  requestUpdate();
}

void SleepPreviewActivity::loadImages() {
  imagePaths = SleepImageUtils::listImageFiles(directoryPath);
  if (selectedIndex >= static_cast<int>(imagePaths.size())) {
    selectedIndex = imagePaths.empty() ? 0 : static_cast<int>(imagePaths.size()) - 1;
  }
}

void SleepPreviewActivity::loop() {
  Activity::loop();

  if (mappedInput.wasReleased(MappedInputManager::Button::Back)) {
    finish();
    return;
  }

  // Touch: a tap anywhere is the Confirm action (use this directory); the
  // Back gesture arrives as Button::Back above.
  int tapX = 0;
  int tapY = 0;
  if (mappedInput.wasReleased(MappedInputManager::Button::Confirm) || mappedInput.wasScreenTapped(tapX, tapY)) {
    selectDirectory();
    return;
  }

  const int itemCount = static_cast<int>(imagePaths.size());
  if (itemCount == 0) {
    return;
  }

  // Swipe up/down pages through the images like the Up/Down buttons.
  const auto swipe = mappedInput.wasSwipe();
  if (swipe == MappedInputManager::SwipeDir::Up) {
    selectImage(ButtonNavigator::nextIndex(selectedIndex, itemCount));
    return;
  }
  if (swipe == MappedInputManager::SwipeDir::Down) {
    selectImage(ButtonNavigator::previousIndex(selectedIndex, itemCount));
    return;
  }

  buttonNavigator.onNextRelease(
      [this, itemCount] { selectImage(ButtonNavigator::nextIndex(selectedIndex, itemCount)); });

  buttonNavigator.onPreviousRelease(
      [this, itemCount] { selectImage(ButtonNavigator::previousIndex(selectedIndex, itemCount)); });
}

void SleepPreviewActivity::selectImage(const int index) {
  {
    RenderLock lock(*this);
    selectedIndex = index;
  }
  requestUpdate();
}

void SleepPreviewActivity::selectDirectory() {
  strncpy(SETTINGS.sleepDirectory, directoryPath.c_str(), sizeof(SETTINGS.sleepDirectory) - 1);
  SETTINGS.sleepDirectory[sizeof(SETTINGS.sleepDirectory) - 1] = '\0';
  SETTINGS.saveToFile();
  showPopupMessage(tr(STR_SELECTED), 700);
  finish();
}

bool SleepPreviewActivity::drawImage(const std::string& imagePath) {
  const auto& metrics = UITheme::getInstance().getMetrics();
  const int top = metrics.topPadding + metrics.headerHeight + metrics.verticalSpacing;
  const Rect contentRect{metrics.contentSidePadding, top, renderer.getScreenWidth() - metrics.contentSidePadding * 2,
                         renderer.getScreenHeight() - (top + metrics.buttonHintsHeight + metrics.verticalSpacing * 2)};

  if (FsHelpers::hasPngExtension(imagePath)) return drawPreviewPng(renderer, contentRect, imagePath);

  HalFile file;
  if (!Storage.openFileForRead("SLP", imagePath, file)) return false;
  Bitmap bitmap(file, true);
  if (bitmap.parseHeaders() != BmpReaderError::Ok) return false;
  drawPreviewBitmap(renderer, contentRect, bitmap);
  return true;
}

void SleepPreviewActivity::render(RenderLock&&) {
  // Decoding can take seconds; the previous screen stays up under the notice.
  if (!imagePaths.empty()) GUI.fillPopupProgress(renderer, GUI.drawPopup(renderer, tr(STR_LOADING_POPUP)), 20);

  std::string subtitle;
  if (!imagePaths.empty()) {
    subtitle = std::to_string(selectedIndex + 1) + "/" + std::to_string(imagePaths.size());
  } else if (directoryPath == SETTINGS.sleepDirectory) {
    subtitle = tr(STR_SELECTED);
  }
  const bool canPage = !imagePaths.empty();
  const auto labels = mappedInput.mapLabels(tr(STR_BACK), tr(STR_USE_DIRECTORY), canPage ? tr(STR_DIR_UP) : "",
                                            canPage ? tr(STR_DIR_DOWN) : "");
  const std::string directoryLabel = SleepImageUtils::getDirectoryLabel(directoryPath);
  const auto drawFrame = [&] {
    drawPreviewFrame(renderer, directoryLabel, subtitle, labels.btn1, labels.btn2, labels.btn3, labels.btn4);
  };

  drawFrame();
  const char* message = nullptr;
  if (imagePaths.empty()) {
    message = tr(STR_NO_FILES_FOUND);
  } else if (!drawImage(imagePaths[selectedIndex])) {
    drawFrame();  // a failed decode can leave part of the picture
    message = tr(STR_INVALID_IMAGE_FILE);
  }
  if (message) renderer.drawCenteredText(UI_10_FONT_ID, renderer.getScreenHeight() / 2 - 10, message);

  renderer.displayBuffer(HalDisplay::FAST_REFRESH);
}
