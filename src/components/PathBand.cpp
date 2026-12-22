#include "PathBand.h"

#include <GfxRenderer.h>

#include <cstdio>

#include "UITheme.h"
#include "fontIds.h"

namespace fui = freeink::ui;

void pathBand(UiAppHost::UiScreen& screen, const GfxRenderer& renderer, const char* path) {
  const auto& metrics = UITheme::getInstance().getMetrics();
  const int lineHeight = renderer.getLineHeight(SMALL_FONT_ID);
  const fui::Rect band = screen.takeBottom(static_cast<int16_t>(lineHeight + metrics.verticalSpacing));
  screen.target().fill(fui::Rect{band.x, band.y, band.width, 3}, fui::Paint::solid(fui::Color::Black));
  const int y = band.y + metrics.verticalSpacing / 2 + (band.height - metrics.verticalSpacing / 2 - lineHeight) / 2;
  const int maxWidth = band.width - metrics.contentSidePadding * 2;

  char shortened[256];
  if (renderer.getTextWidth(SMALL_FONT_ID, path) > maxWidth) {
    constexpr char ellipsis[] = "\xe2\x80\xa6";
    const int available = maxWidth - renderer.getTextWidth(SMALL_FONT_ID, ellipsis);
    while (*path && renderer.getTextWidth(SMALL_FONT_ID, path) > available) {
      ++path;
      while ((static_cast<unsigned char>(*path) & 0xC0) == 0x80) ++path;  // to the next whole character
    }
    snprintf(shortened, sizeof(shortened), "%s%s", ellipsis, path);
    path = shortened;
  }
  renderer.drawText(SMALL_FONT_ID, band.x + metrics.contentSidePadding, y, path);
}
