"""Run with python3 test/test_clipping_highlight_planes.py (requires a host C++ compiler)."""

from pathlib import Path
import subprocess
import tempfile

ROOT = Path(__file__).resolve().parents[1]
source = (ROOT / "src/activities/reader/EpubReaderActivity.cpp").read_text()
fill = "const auto fillHighlight =" + source.split("const auto fillHighlight =", 1)[1].split("\n  uint16_t pageWordIndex", 1)[0]
render = "auto renderGrayscalePass =" + source.split("auto renderGrayscalePass =", 1)[1].split("\n\n  if (pageHasImagesNeedingDecode)", 1)[0]
harness = r"""
#include <cassert>
#include <memory>
enum class Color { LightGray };
struct GfxRenderer {
  unsigned ditherRects = 0;
  void fillRectDither(int, int, int, int, Color) { ++ditherRects; }
};
int main() {
  GfxRenderer renderer;
""" + fill + r"""
  // Saved clippings are shaded once, in the B/W pass.
  fillHighlight(1, 1, 4, 4);
  assert(renderer.ditherRects == 1u);
  int order = 0;
  int statusBars = 0;
  struct Page {
    int& order;
    void render(GfxRenderer&, int, int, int) { ++order; }
    void renderImages(GfxRenderer&, int, int, int) { ++order; }
  };
  auto page = std::make_unique<Page>(order);
  const int fontId = 0, orientedMarginTop = 0, orientedMarginLeft = 0;
  bool absoluteImageGrayscale = false;
  bool needsTextGrayscale = true;
  auto renderStatusBar = [&] { ++statusBars; };
  (void)orientedMarginTop;
""" + render + r"""
  // The anti-aliasing pass draws the page once and never the highlights.
  renderGrayscalePass();
  assert(order == 1 && statusBars == 0);
  needsTextGrayscale = false;
  absoluteImageGrayscale = true;
  renderGrayscalePass();
  assert(order == 2 && statusBars == 1);
}
"""
with tempfile.TemporaryDirectory() as directory:
    cpp = Path(directory) / "highlight.cpp"
    executable = Path(directory) / "highlight"
    cpp.write_text(harness)
    subprocess.run(["c++", "-std=c++20", "-Wall", "-Wextra", "-Werror", str(cpp), "-o", str(executable)], check=True)
    subprocess.run([str(executable)], check=True)
print("Clipping highlight plane regression checks passed")
