#pragma once

#include <I18n.h>

#include <functional>
#include <memory>
#include <string>
#include <vector>

#include "util/Dictionary.h"
#include "vocabulary/VocabularyStore.h"

class DictionaryDefinitionActivity;
class GfxRenderer;
class MappedInputManager;

// The configured dictionary (SETTINGS.dictionaryName), opened once for a lookup
// screen: word select, lookup history, spelling suggestions and the Dictionary
// app. The owning screen must stay alive under the definition screen it opens,
// which keeps looking words up in this dictionary (lookups from inside a
// definition).
//
// The definition screen finishes with isCancelled = false on a short Back (back
// to the screen that opened it) and isCancelled = true on a long Back (back to
// the book).
class DictionaryLookup {
 public:
  struct Outcome {
    std::unique_ptr<DictionaryDefinitionActivity> definition;  // set on a hit
    std::vector<std::string> suggestions;                      // near spellings on a miss, if asked for
    StrId message = StrId::STR_DICT_NOT_FOUND;                 // why there is no definition
  };

  // Looks the word up and, on a hit, records it in the lookup history and
  // builds the definition screen. busy(message) is called before the one-time
  // index build ("Indexing" on a dictionary's first use) so the caller can
  // paint a status popup.
  // A lookup from a book passes its vocabulary context: a hit is then also
  // appended to the vocabulary export when that setting is on.
  Outcome find(GfxRenderer& renderer, MappedInputManager& mappedInput, const std::string& word, bool wantSuggestions,
               const VocabularyContext* vocabulary = nullptr, const std::function<void(StrId)>& busy = nullptr);

  static constexpr size_t MAX_SUGGESTIONS = 8;

 private:
  Dictionary dict;
  std::string openedName;
  bool openOk = false;
  bool needsIndex = false;
};
