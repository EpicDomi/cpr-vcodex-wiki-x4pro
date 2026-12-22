#include "WikiPictureActivity.h"

#include <GfxRenderer.h>
#include <I18n.h>

#include <algorithm>

#include "CrossPointSettings.h"
#include "WikiLayout.h"
#include "activities/reader/ReaderUtils.h"
#include "components/UITheme.h"

WikiPictureActivity::WikiPictureActivity(GfxRenderer& renderer, MappedInputManager& mappedInput,
                                         std::shared_ptr<WikiSession> session, uint32_t image)
    : Activity("WikiPicture", renderer, mappedInput), session_(std::move(session)), image_(image) {}

void WikiPictureActivity::onEnter() {
  Activity::onEnter();
  const auto& metrics = UITheme::getInstance().getMetrics();
  areaX_ = 0;
  areaY_ = metrics.topPadding;
  areaW_ = renderer.getScreenWidth();
  areaH_ = renderer.getScreenHeight() - areaY_ - metrics.buttonHintsHeight;
  xwa::ImageRecord rec;
  failed_ = !session_->archive().imageRecord(image_, rec) || rec.width == 0 || rec.height == 0;
  srcW_ = rec.width;
  srcH_ = rec.height;
  {
    RenderLock lock(*this);
    layout();
  }
  requestUpdate();
}

void WikiPictureActivity::onExit() {
  pixmap_.release();
  Activity::onExit();
}

void WikiPictureActivity::layout() {
  if (failed_) return;
  // Fitted: as large as fits. Enlarged: the stored pixels, or twice the
  // fitted size for small pictures.
  const float fit = std::min(static_cast<float>(areaW_) / srcW_, static_cast<float>(areaH_) / srcH_);
  const float scale = zoomed_ ? std::max(1.0f, fit * 2) : fit;
  scaledW_ = std::max(1, static_cast<int>(srcW_ * scale));
  scaledH_ = std::max(1, static_cast<int>(srcH_ * scale));
  clampView();
  decode();
}

void WikiPictureActivity::clampView() {
  viewX_ = std::max(0, std::min(viewX_, scaledW_ - areaW_));
  viewY_ = std::max(0, std::min(viewY_, scaledH_ - areaH_));
}

void WikiPictureActivity::decode() {
  pixmap_.release();
  const int w = std::min(areaW_, scaledW_);
  const int h = std::min(areaH_, scaledH_);
  // The visible part in four greys; when that does not fit in RAM, it is
  // drawn while decoding, in black and white.
  direct_ = !wiki::decodePictureRegion(*session_, image_, scaledW_, scaledH_, viewX_, viewY_, w, h, pixmap_);
}

void WikiPictureActivity::loop() {
  if (mappedInput.wasReleased(MappedInputManager::Button::Back)) {
    finish();
    return;
  }
  int tx = 0;
  int ty = 0;
  const bool tapped = mappedInput.hasTouch() && mappedInput.wasScreenTapped(tx, ty);
  if (!failed_ && (tapped || mappedInput.wasReleased(MappedInputManager::Button::Confirm))) {
    RenderLock lock(*this);
    zoomed_ = !zoomed_;
    if (zoomed_ && tapped) {
      // Enlarge around the tapped point.
      const float fit = std::min(static_cast<float>(areaW_) / srcW_, static_cast<float>(areaH_) / srcH_);
      const float zoom = std::max(1.0f, fit * 2) / fit;
      const int fx = tx - (areaW_ - static_cast<int>(srcW_ * fit)) / 2;
      const int fy = ty - areaY_ - (areaH_ - static_cast<int>(srcH_ * fit)) / 2;
      viewX_ = static_cast<int>(fx * zoom) - areaW_ / 2;
      viewY_ = static_cast<int>(fy * zoom) - areaH_ / 2;
    } else {
      viewX_ = viewY_ = 0;
    }
    layout();
    requestUpdate();
    return;
  }
  if (!zoomed_) {
    // Fitted to the screen, a page turn (buttons or swipe) goes back to the
    // article, as Back does. Zoomed in, they pan the picture instead.
    const auto turn = ReaderUtils::detectPageTurn(mappedInput);
    const auto touch =
        ReaderUtils::detectTouchPageTurn(renderer, mappedInput, false, SETTINGS.wikiPageSwipeVertical != 0 ? 1 : 0);
    if (turn.next || turn.prev || touch.next || touch.prev) finish();
    return;
  }
  int dx = 0;
  int dy = 0;
  const auto swipe = mappedInput.wasSwipe();
  if (swipe == MappedInputManager::SwipeDir::Up) dy = 1;
  if (swipe == MappedInputManager::SwipeDir::Down) dy = -1;
  // The Back swipe (from the left or right edge, per Settings) is not a pan.
  const bool backSwipe = mappedInput.wasBackGesture();
  if (swipe == MappedInputManager::SwipeDir::Left && !backSwipe) dx = 1;
  if (swipe == MappedInputManager::SwipeDir::Right && !backSwipe) dx = -1;
  if (mappedInput.wasReleased(MappedInputManager::Button::Left)) dx = -1;
  if (mappedInput.wasReleased(MappedInputManager::Button::Right)) dx = 1;
  const auto turn = ReaderUtils::detectPageTurn(mappedInput);
  if (turn.next) dy = 1;
  if (turn.prev) dy = -1;
  if (dx == 0 && dy == 0) return;
  RenderLock lock(*this);
  const int oldX = viewX_;
  const int oldY = viewY_;
  viewX_ += dx * areaW_ / 2;
  viewY_ += dy * areaH_ / 2;
  clampView();
  if (viewX_ == oldX && viewY_ == oldY) return;  // at the edge already
  decode();
  requestUpdate();
}

void WikiPictureActivity::render(RenderLock&&) {
  renderer.clearScreen();
  const int w = std::min(areaW_, scaledW_);
  const int h = std::min(areaH_, scaledH_);
  const int x = areaX_ + (areaW_ - w) / 2;
  const int y = areaY_ + (areaH_ - h) / 2;
  auto drawPicture = [&]() {
    if (pixmap_.valid()) pixmap_.draw(renderer, x, y);
  };
  if (failed_) {
    wiki::drawMessage(renderer, tr(STR_WIKI_ARTICLE_DAMAGED));
  } else if (direct_) {
    if (!wiki::drawPictureRegion(renderer, *session_, image_, scaledW_, scaledH_, viewX_, viewY_, w, h, x, y)) {
      renderer.clearScreen();
      wiki::drawMessage(renderer, tr(STR_WIKI_ARTICLE_DAMAGED));
    }
  } else {
    drawPicture();
  }
  const auto labels = mappedInput.mapLabels(tr(STR_BACK),
                                            failed_   ? ""
                                            : zoomed_ ? tr(STR_WIKI_FIT)
                                                      : tr(STR_WIKI_ZOOM),
                                            zoomed_ ? tr(STR_DIR_LEFT) : "", zoomed_ ? tr(STR_DIR_RIGHT) : "");
  auto drawHints = [&]() { GUI.drawButtonHints(renderer, labels.btn1, labels.btn2, labels.btn3, labels.btn4); };
  drawHints();
  if (pixmap_.valid()) {
    const bool shown = ReaderUtils::displayAbsoluteGreys(renderer, HalDisplay::HALF_REFRESH, [&]() {
      drawPicture();
      drawHints();
    });
    if (shown) return;
  }
  renderer.displayBuffer(HalDisplay::HALF_REFRESH);
  if (pixmap_.valid()) ReaderUtils::renderAntiAliased(renderer, drawPicture);
}
