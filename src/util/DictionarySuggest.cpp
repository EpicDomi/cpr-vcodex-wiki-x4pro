// "Did you mean" spellings for a word the dictionary does not have (carried over
// from vCodex's own dictionary). Kept apart from Dictionary.cpp, which tracks
// CrossPoint upstream.
#include <MemoryBudget.h>

#include <algorithm>
#include <cctype>
#include <cstdlib>
#include <cstring>

#include "Dictionary.h"
#include "StringUtils.h"

namespace {

constexpr size_t MAX_CANDIDATES = 24;
constexpr size_t MAX_EDIT_DISTANCE_BYTES = 64;
// Samples scanned on each side of where the word would sort; one sample covers
// SAMPLE_INTERVAL (256) index entries, so about 2,300 headwords are scored.
constexpr uint32_t SAMPLES_EACH_SIDE = 4;
// Sampled-offset sidecar header (see Dictionary.cpp): six uint32 fields.
constexpr size_t SIDECAR_HEADER_BYTES = 6 * sizeof(uint32_t);

// Lowercase ASCII with Latin-1 accents folded (á -> a, ñ -> n, ç -> c), so a
// missing accent costs nothing in the score.
std::string foldForScore(const char* word) {
  std::string out;
  const size_t len = strlen(word);
  out.reserve(len);
  for (size_t i = 0; i < len; ++i) {
    const auto c = static_cast<unsigned char>(word[i]);
    if (c < 0x80) {
      if (std::isalnum(c)) out.push_back(static_cast<char>(std::tolower(c)));
      continue;
    }
    if (c == 0xC3 && i + 1 < len) {
      const auto n = static_cast<unsigned char>(word[i + 1]) | 0x20;  // fold upper to lower
      char folded = '\0';
      if (n >= 0xA0 && n <= 0xA5)
        folded = 'a';
      else if (n == 0xA7)
        folded = 'c';
      else if (n >= 0xA8 && n <= 0xAB)
        folded = 'e';
      else if (n >= 0xAC && n <= 0xAF)
        folded = 'i';
      else if (n == 0xB1)
        folded = 'n';
      else if ((n >= 0xB2 && n <= 0xB6) || n == 0xB8)
        folded = 'o';
      else if (n >= 0xB9 && n <= 0xBC)
        folded = 'u';
      else if (n == 0xBD || n == 0xBF)
        folded = 'y';
      if (folded != '\0') {
        out.push_back(folded);
        ++i;
        continue;
      }
    }
    out.push_back(static_cast<char>(c));  // other scripts score byte by byte
  }
  return out;
}

int commonPrefixLength(const std::string& a, const std::string& b) {
  const size_t maxLen = std::min(a.size(), b.size());
  size_t len = 0;
  while (len < maxLen && a[len] == b[len]) ++len;
  return static_cast<int>(len);
}

// Levenshtein distance, giving up (maxDist + 1) once every path exceeds maxDist.
int editDistanceLimited(const std::string& a, const std::string& b, const int maxDist) {
  const int m = static_cast<int>(a.size());
  const int n = static_cast<int>(b.size());
  if (std::abs(m - n) > maxDist) return maxDist + 1;
  if (n > static_cast<int>(MAX_EDIT_DISTANCE_BYTES) || m > static_cast<int>(MAX_EDIT_DISTANCE_BYTES)) {
    return maxDist + 1;
  }
  int dp[MAX_EDIT_DISTANCE_BYTES + 1];
  for (int j = 0; j <= n; ++j) dp[j] = j;
  for (int i = 1; i <= m; ++i) {
    int prev = dp[0];
    dp[0] = i;
    int rowMin = dp[0];
    for (int j = 1; j <= n; ++j) {
      const int old = dp[j];
      dp[j] = a[i - 1] == b[j - 1] ? prev : 1 + std::min({prev, dp[j], dp[j - 1]});
      prev = old;
      rowMin = std::min(rowMin, dp[j]);
    }
    if (rowMin > maxDist) return maxDist + 1;
  }
  return dp[n];
}

struct Candidate {
  std::string word;
  int score;
  int commonPrefix;
  int lengthDelta;
};

bool candidateBetter(const Candidate& a, const Candidate& b) {
  if (a.score != b.score) return a.score < b.score;
  if (a.commonPrefix != b.commonPrefix) return a.commonPrefix > b.commonPrefix;
  if (a.lengthDelta != b.lengthDelta) return a.lengthDelta < b.lengthDelta;
  return a.word.size() < b.word.size();
}

}  // namespace

void Dictionary::suggest(const char* word, std::vector<std::string>& out, const size_t maxResults) {
  out.clear();
  if (!word || word[0] == '\0' || maxResults == 0) return;
  LookupSession session;
  if (!openSession(session)) return;

  const std::string target = cleanWord(word);
  if (target.empty()) return;
  const std::string scoreWord = foldForScore(target.c_str());
  if (scoreWord.empty()) return;
  const int maxDistance = std::max(2, static_cast<int>(scoreWord.size()) / 3 + 1);

  // Start a few samples before where the word would sort; without a sidecar the
  // whole index would have to be read, which a suggestion is not worth.
  if (session.sampleCount == 0) return;
  const auto sampleOffset = [&session](const uint32_t index, uint32_t& offset) {
    return session.qidx.seekSet(SIDECAR_HEADER_BYTES + static_cast<size_t>(index) * sizeof(uint32_t)) &&
           session.qidx.read(&offset, sizeof(offset)) == static_cast<int>(sizeof(offset));
  };
  // Last sample whose headword sorts below the word.
  uint32_t lo = 0;
  uint32_t hi = session.sampleCount - 1;
  while (lo < hi) {
    const uint32_t mid = (lo + hi + 1) / 2;
    uint32_t offset = 0;
    if (!sampleOffset(mid, offset) || !session.idx.seekSet(offset) ||
        readWordInto(session.idx, wordBuf, sizeof(wordBuf)) < 0) {
      return;
    }
    if (StringUtils::asciiCaseCmp(wordBuf, target.c_str()) < 0) {
      lo = mid;
    } else {
      hi = mid - 1;
    }
  }
  const uint32_t firstSample = lo > SAMPLES_EACH_SIDE ? lo - SAMPLES_EACH_SIDE : 0;
  uint32_t scanFrom = 0;
  if (!sampleOffset(firstSample, scanFrom) || !session.idx.seekSet(scanFrom)) return;
  const uint32_t entriesToScan = (lo - firstSample + SAMPLES_EACH_SIDE + 1) * SAMPLE_INTERVAL;

  // 24 candidates of a few dozen bytes each; refuse rather than fragment a tight heap.
  if (MemoryBudget::maxAllocHeap() < 16 * 1024) return;
  std::vector<Candidate> candidates;
  candidates.reserve(MAX_CANDIDATES);
  for (uint32_t i = 0; i < entriesToScan && static_cast<uint32_t>(session.idx.position()) < session.idxSize; ++i) {
    if (readWordInto(session.idx, wordBuf, sizeof(wordBuf)) < 0) break;
    uint8_t skip[8];
    if (session.idx.read(skip, sizeof(skip)) != static_cast<int>(sizeof(skip))) break;
    if (StringUtils::asciiCaseCmp(wordBuf, target.c_str()) == 0) continue;

    const std::string scoreKey = foldForScore(wordBuf);
    const int score = editDistanceLimited(scoreKey, scoreWord, maxDistance);
    if (score > maxDistance) continue;
    Candidate candidate{wordBuf, score, commonPrefixLength(scoreKey, scoreWord),
                        std::abs(static_cast<int>(scoreKey.size()) - static_cast<int>(scoreWord.size()))};
    if (candidates.size() < MAX_CANDIDATES) {
      candidates.push_back(std::move(candidate));
      continue;
    }
    auto worst = std::max_element(candidates.begin(), candidates.end(), candidateBetter);
    if (candidateBetter(candidate, *worst)) *worst = std::move(candidate);
  }

  std::sort(candidates.begin(), candidates.end(), candidateBetter);
  for (auto& candidate : candidates) {
    const bool seen = std::any_of(out.begin(), out.end(), [&candidate](const std::string& existing) {
      return StringUtils::asciiCaseCmp(existing.c_str(), candidate.word.c_str()) == 0;
    });
    if (seen) continue;
    out.push_back(std::move(candidate.word));
    if (out.size() >= maxResults) break;
  }
}
