#include "ImageOpsConfig.h"

#if CROSSPOINT_ACCELERATED_IMAGES
#include <cstring>

#include "ImageOps.h"


namespace imageops {
namespace {

void scalarSpan(const uint8_t* input, uint8_t* output, size_t count, int x, int y) {
  // Fork: the same calibrated quantization as DitherUtils.h applyBayerDither4Level
  // (four panel levels at 0/85/170/255, fractional level spread over a 4x4 cell), so
  // accelerated and scalar converters draw and cache identical pixels.
  static constexpr uint8_t BAYER[4][4] = {{0, 8, 2, 10}, {12, 4, 14, 6}, {3, 11, 1, 9}, {15, 7, 13, 5}};
  const auto* row = BAYER[static_cast<unsigned>(y) & 3];
  const unsigned phase = static_cast<unsigned>(x) & 3;
  for (size_t i = 0; i < count; ++i) {
    const uint16_t scaled = static_cast<uint16_t>(input[i]) * 3;
    uint8_t level = static_cast<uint8_t>(scaled / 255);
    const uint16_t threshold = static_cast<uint16_t>(row[(phase + (i & 3)) & 3]) * 16 + 8;
    if (level < 3 && scaled % 255 > threshold) ++level;
    output[i] = level;
  }
}

}  // namespace

void ditherBayer4LevelSpan(const uint8_t* input, uint8_t* output, size_t count, int x, int y) {
  // Fork: the S3 vector kernel computes upstream's offset dither; the calibrated
  // quantization above has no vector form yet, so every target runs it scalar.
  scalarSpan(input, output, count, x, y);
}

}  // namespace imageops
#endif
