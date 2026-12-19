#include "DictionaryLookup.h"

#include <Logging.h>
#include <Memory.h>
#include <freertos/FreeRTOS.h>
#include <freertos/task.h>

#include "CrossPointSettings.h"
#include "DictionaryDefinitionActivity.h"
#include "DictionaryHistory.h"

namespace {
void indexBuildYield(void*) { vTaskDelay(1); }
}  // namespace

DictionaryLookup::Outcome DictionaryLookup::find(GfxRenderer& renderer, MappedInputManager& mappedInput,
                                                 const std::string& word, const bool wantSuggestions,
                                                 const VocabularyContext* vocabulary,
                                                 const std::function<void(StrId)>& busy) {
  Outcome outcome;
  if (SETTINGS.dictionaryName[0] == '\0') {
    outcome.message = StrId::STR_DICT_NO_DICT_SET;
    return outcome;
  }
  // The dictionary can change in settings while this screen is stacked.
  if (openedName != SETTINGS.dictionaryName) {
    openedName = SETTINGS.dictionaryName;
    openOk = dict.open(SETTINGS.dictionaryName);
    // needsIndex() opens and validates the sidecars: ask once per open.
    needsIndex = openOk && dict.needsIndex();
  }
  if (!openOk) {
    outcome.message = StrId::STR_DICT_ERROR;
    return outcome;
  }
  // Only the one-time index build gets a status popup: a popup costs a screen
  // refresh, longer than the lookup itself, and the definition follows at once.
  if (busy && needsIndex) busy(StrId::STR_DICT_INDEXING);
  if (needsIndex) {
    Dictionary::IndexResult indexResult = Dictionary::IndexResult::Ok;
    if (!dict.buildIndex(&indexBuildYield, nullptr, &indexResult)) {
      // A failed build retries on the next lookup.
      outcome.message =
          indexResult == Dictionary::IndexResult::LowMemory ? StrId::STR_DICT_LOW_MEMORY : StrId::STR_DICT_READ_FAILED;
      return outcome;
    }
    needsIndex = false;
  }

  std::string definition;
  std::string headword;
  auto result = Dictionary::LookupResult::NotFound;
  if (!dict.lookup(word.c_str(), definition, headword, &result)) {
    switch (result) {
      case Dictionary::LookupResult::Decompress:
        outcome.message = StrId::STR_DICT_DECOMPRESS_ERROR;
        break;
      case Dictionary::LookupResult::LowMemory:
        outcome.message = StrId::STR_DICT_LOW_MEMORY;
        break;
      case Dictionary::LookupResult::ReadError:
        outcome.message = StrId::STR_DICT_READ_FAILED;
        break;
      case Dictionary::LookupResult::NotFound:
      default:
        outcome.message = StrId::STR_DICT_NOT_FOUND;
        if (wantSuggestions) dict.suggest(word.c_str(), outcome.suggestions, MAX_SUGGESTIONS);
        break;
    }
    return outcome;
  }

  DictionaryHistory::add(word);
  if (vocabulary && SETTINGS.vocabularyHistoryEnabled &&
      !VocabularyStore::append(*vocabulary, word, headword, definition, dict.definitionsAreHtml())) {
    LOG_ERR("VOCAB", "Could not save successful dictionary lookup");
  }
  outcome.definition = makeUniqueNoThrow<DictionaryDefinitionActivity>(
      renderer, mappedInput, std::move(headword), std::move(definition), dict.definitionsAreHtml());
  if (!outcome.definition || !outcome.definition->enableLookup(dict, std::string(word))) {
    LOG_ERR("DICT", "OOM: definition activity");
    outcome.definition.reset();
    outcome.message = StrId::STR_DICT_LOW_MEMORY;
  }
  return outcome;
}
