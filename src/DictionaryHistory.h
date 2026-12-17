#pragma once

#include <string>
#include <vector>

// Recently looked-up words, newest first, shared by every dictionary screen.
// Stored as one word per line in /.crosspoint/dictionary_history.txt.
namespace DictionaryHistory {

constexpr size_t MAX_ITEMS = 15;

std::vector<std::string> load();
void add(const std::string& word);
void clear();

}  // namespace DictionaryHistory
