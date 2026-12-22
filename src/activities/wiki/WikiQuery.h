#pragma once

#include <cstddef>
#include <string>

namespace wiki {

// The longest text worth searching titles for.
constexpr size_t MAX_QUERY_BYTES = 80;

// Turns text selected in a book into a title search: one line, single spaces,
// no possessive ending ("Paul Atreides's" finds "Paul Atreides"), and no longer
// than a title. `text` has already been trimmed of edge punctuation.
inline std::string queryFromSelection(const std::string& text) {
  std::string out;
  for (size_t i = 0; i < text.size(); ++i) {
    const auto c = static_cast<unsigned char>(text[i]);
    // U+00AD, a soft hyphen: only a hint for breaking lines.
    if (c == 0xC2 && i + 1 < text.size() && static_cast<unsigned char>(text[i + 1]) == 0xAD) {
      ++i;
      continue;
    }
    const bool noBreakSpace = c == 0xC2 && i + 1 < text.size() && static_cast<unsigned char>(text[i + 1]) == 0xA0;
    if (noBreakSpace) ++i;
    if (noBreakSpace || c == ' ' || (c >= '\t' && c <= '\r')) {
      if (!out.empty() && out.back() != ' ') out.push_back(' ');
    } else {
      out.push_back(static_cast<char>(c));
    }
  }
  if (out.size() > MAX_QUERY_BYTES) {
    const size_t space = out.rfind(' ', MAX_QUERY_BYTES);
    size_t cut = space != std::string::npos ? space : MAX_QUERY_BYTES;
    while (cut > 0 && (static_cast<unsigned char>(out[cut]) & 0xC0) == 0x80) --cut;
    out.resize(cut);
  }
  while (!out.empty() && out.back() == ' ') out.pop_back();
  for (const char* ending : {"'s", "\xE2\x80\x99s"}) {
    const std::string suffix(ending);
    if (out.size() > suffix.size() && out.compare(out.size() - suffix.size(), suffix.size(), suffix) == 0) {
      out.resize(out.size() - suffix.size());
      break;
    }
  }
  return out;
}

}  // namespace wiki
