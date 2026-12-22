"""Compile the text reader's Markdown span parser on the host and check bold and italic."""

from pathlib import Path
import subprocess
import tempfile

ROOT = Path(__file__).resolve().parents[1]
source = (ROOT / "src/activities/reader/TxtReaderActivity.cpp").read_text(encoding="utf-8")
start = source.index("EpdFontFamily::Style combineMarkdownStyle")
parser = source[start : source.index("TxtReaderActivity::TextLine makePlainTextLine")]

# Input line -> spans as "[text|style]", style 1 bold, 2 italic, 3 both.
CASES = {
    "and *italic* words.": "[and |0][italic|2][ words.|0]",
    "x _it_ y": "[x |0][it|2][ y|0]",
    "my_file_name and other_file_name": "[my_file_name and other_file_name|0]",
    "2 * 3 * 4": "[2 * 3 * 4|0]",
    "***both*** a": "[both|3][ a|0]",
    "**b** *i*": "[b|1][ |0][i|2]",
    "*open only": "[*open only|0]",
    "`a*b*c` d": "[a*b*c d|0]",
}

harness = r"""
#include <cctype>
#include <cstdint>
#include <iostream>
#include <string>
#include <vector>
struct EpdFontFamily { enum Style : uint8_t { REGULAR = 0, BOLD = 1, ITALIC = 2, BOLD_ITALIC = 3 }; };
struct TxtReaderActivity {
  struct Span { std::string text; uint8_t style; };
  struct TextLine { std::string text; std::vector<Span> spans; };
};
""" + parser + r"""
int main() {
  for (std::string text; std::getline(std::cin, text);) {
    TxtReaderActivity::TextLine line;
    parseMarkdownInlineSpans(line, text, EpdFontFamily::REGULAR);
    for (const auto& span : line.spans) std::cout << '[' << span.text << '|' << int(span.style) << ']';
    std::cout << '\n';
  }
}
"""

with tempfile.TemporaryDirectory() as directory:
    path = Path(directory) / "spans.cpp"
    path.write_text(harness, encoding="utf-8")
    program = Path(directory) / "spans"
    subprocess.run(["c++", "-std=c++20", str(path), "-o", str(program)], check=True)
    result = subprocess.run([str(program)], input="\n".join(CASES) + "\n", capture_output=True, text=True, check=True)

for (text, expected), got in zip(CASES.items(), result.stdout.splitlines(), strict=True):
    assert got == expected, f"{text!r}: expected {expected}, got {got}"
print("Markdown span checks passed")
