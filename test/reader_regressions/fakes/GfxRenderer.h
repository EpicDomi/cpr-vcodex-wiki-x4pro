#pragma once

#include <EpdFontFamily.h>

#include <cstring>

namespace BidiUtils {
enum class BidiBaseDir : signed char { AUTO = -1, LTR = 0, RTL = 1 };
}  // namespace BidiUtils

class GfxRenderer {
 public:
  enum class TextMeasureMode { Layout, Rendered };
  struct LaidOutText {
    const char* text;
    const char* display;
  };
  bool glyphIntersectsStrip(int, int, int, int) const { return true; }
  int getTextAdvanceX(int fontId, const LaidOutText& text, EpdFontFamily::Style style, int8_t tracking = 0,
                      BidiUtils::BidiBaseDir baseDir = BidiUtils::BidiBaseDir::AUTO,
                      TextMeasureMode mode = TextMeasureMode::Layout) const {
    return getTextAdvanceX(fontId, text.display ? text.display : text.text, style, tracking, baseDir, mode);
  }
  void drawText(int, int, int, const LaidOutText&, bool = true, EpdFontFamily::Style = EpdFontFamily::REGULAR,
                BidiUtils::BidiBaseDir = BidiUtils::BidiBaseDir::AUTO, int8_t = 0) const {}
  bool isFontCacheScanning() const { return false; }
  int getFontAscenderSize(int) const { return 20; }
  int getScreenWidth() const { return 800; }
  int getTextAdvanceX(int, const char* text, EpdFontFamily::Style, int8_t = 0,
                      BidiUtils::BidiBaseDir = BidiUtils::BidiBaseDir::AUTO,
                      TextMeasureMode = TextMeasureMode::Layout) const {
    return text ? static_cast<int>(std::strlen(text)) : 0;
  }
  int getTextWidth(int, const char* text, EpdFontFamily::Style = EpdFontFamily::REGULAR,
                   BidiUtils::BidiBaseDir = BidiUtils::BidiBaseDir::AUTO) const {
    return text ? static_cast<int>(std::strlen(text)) : 0;
  }
  void drawText(int, int, int, const char*, bool = true, EpdFontFamily::Style = EpdFontFamily::REGULAR,
                BidiUtils::BidiBaseDir = BidiUtils::BidiBaseDir::AUTO, int8_t = 0) const {}
  void drawLine(int, int, int, int, int, bool) const {}
  bool ensureFontLoaded(int) const { return true; }
  bool getCodepointMetrics(int, uint32_t, EpdFontFamily::Style, int32_t& advanceFP, int& top) const {
    advanceFP = 8 << 4;
    top = 10;
    return true;
  }
  int getLineHeight(int, float compression = 1.0f) const { return static_cast<int>(24 * compression + 0.5f); }
  int getSpaceWidth(int, EpdFontFamily::Style = EpdFontFamily::REGULAR) const { return 1; }
};
