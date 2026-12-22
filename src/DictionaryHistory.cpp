#include "DictionaryHistory.h"

#include <HalStorage.h>

#include <algorithm>

#include "util/Dictionary.h"

namespace {
constexpr const char* HISTORY_PATH = "/.crosspoint/dictionary_history.txt";
constexpr const char* HISTORY_TMP_PATH = "/.crosspoint/dictionary_history.txt.tmp";
constexpr size_t MAX_WORD_BYTES = 128;
}  // namespace

namespace DictionaryHistory {

std::vector<std::string> load() {
  std::vector<std::string> history;
  HalFile file;
  if (!Storage.openFileForRead("DICT", HISTORY_PATH, file)) return history;
  std::string line;
  while (history.size() < MAX_ITEMS) {
    const int c = file.read();
    if (c < 0) break;
    if (c == '\r') continue;
    if (c == '\n') {
      if (!line.empty()) history.push_back(std::move(line));
      line.clear();
      continue;
    }
    if (line.size() < MAX_WORD_BYTES) line.push_back(static_cast<char>(c));
  }
  if (!line.empty() && history.size() < MAX_ITEMS) history.push_back(std::move(line));
  file.close();
  return history;
}

void add(const std::string& word) {
  const std::string cleaned = Dictionary::cleanWord(word.c_str());
  if (cleaned.empty()) return;

  auto history = load();
  history.erase(std::remove(history.begin(), history.end(), cleaned), history.end());
  history.insert(history.begin(), cleaned);
  if (history.size() > MAX_ITEMS) history.resize(MAX_ITEMS);

  Storage.mkdir("/.crosspoint");
  Storage.remove(HISTORY_TMP_PATH);
  HalFile file;
  if (!Storage.openFileForWrite("DICT", HISTORY_TMP_PATH, file)) return;
  bool written = true;
  for (const std::string& item : history) {
    written =
        written && file.write(item.c_str(), item.size()) == item.size() && file.write(static_cast<uint8_t>('\n')) == 1;
  }
  file.flush();
  file.close();
  // A full card must not replace the old history with a cut-off one.
  if (!written || !Storage.replaceFile(HISTORY_TMP_PATH, HISTORY_PATH)) Storage.remove(HISTORY_TMP_PATH);
}

void clear() { Storage.remove(HISTORY_PATH); }

}  // namespace DictionaryHistory
