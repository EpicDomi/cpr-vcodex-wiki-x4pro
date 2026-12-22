#include "BookMove.h"

#include <Epub.h>
#include <FsHelpers.h>
#include <HalStorage.h>
#include <Logging.h>

#include <functional>

#include "BookCacheUtils.h"
#include "BookIdentity.h"
#include "ClippingStore.h"
#include "CrossPointState.h"
#include "FavoritesStore.h"
#include "ReadingStatsStore.h"
#include "RecentBooksStore.h"

namespace {
constexpr char CACHE_ROOT[] = "/.crosspoint";

// The folder a book at `to` will use. For an EPUB the key holds the file's size
// and date too, and those come from the file as it is now.
std::string movedCachePath(const std::string& from, const std::string& to) {
  // Key only: an old path-only cache for `to` belongs to a different book.
  if (FsHelpers::hasEpubExtension(to)) return Epub::makeCachePath(to, CACHE_ROOT, from);
  return bookCachePath(to);
}

bool moveState(const std::string& from, const std::string& to, bool& moved) {
  moved = false;
  if (from.empty() || !Storage.exists(from.c_str())) return true;
  // Another kind of file cannot use this cache; it is built again.
  if (to.empty()) return true;
  if (Storage.exists(to.c_str())) {
    LOG_ERR("BMV", "State target already exists: %s", to.c_str());
    return false;
  }
  moved = Storage.rename(from.c_str(), to.c_str());
  if (!moved) LOG_ERR("BMV", "Failed to move state: %s -> %s", from.c_str(), to.c_str());
  return moved;
}

void rollBackState(const std::string& from, const std::string& to, const bool moved) {
  if (moved && !Storage.rename(to.c_str(), from.c_str())) {
    LOG_ERR("BMV", "Failed to roll back state: %s -> %s", to.c_str(), from.c_str());
  }
}
}  // namespace

bool BookMove::moveFile(const std::string& from, const std::string& to) {
  if (from == to) return true;
  if (Storage.exists(to.c_str())) return false;

  const std::string oldCache = bookCachePath(from);
  // An extension change turns the file into another kind of book.
  const bool sameKind = FsHelpers::hasEpubExtension(from) == FsHelpers::hasEpubExtension(to) &&
                        FsHelpers::hasXtcExtension(from) == FsHelpers::hasXtcExtension(to);
  const std::string newCache = sameKind ? movedCachePath(from, to) : std::string();
  const std::string bookId = oldCache.empty() ? std::string() : BookIdentity::resolveStableBookId(from);
  if (!oldCache.empty() && BookIdentity::isLegacyBookId(bookId)) {
    LOG_ERR("BMV", "Cannot safely move a book without a content identity: %s", from.c_str());
    return false;
  }

  // Laid-out chapters hold picture paths inside the old folder. The reader lays
  // them out again and finds its place from the saved text position.
  const std::string sections = oldCache + "/sections";
  if (!oldCache.empty() && Storage.exists(sections.c_str())) Storage.removeDir(sections.c_str());

  const std::string oldMetadata = from + ".metadata.json";
  const std::string newMetadata = to + ".metadata.json";
  bool cacheMoved = false;
  bool metadataMoved = false;
  if (!moveState(oldCache, newCache, cacheMoved)) return false;
  if (!moveState(oldMetadata, newMetadata, metadataMoved)) {
    rollBackState(oldCache, newCache, cacheMoved);
    return false;
  }
  if (!ClippingStore::moveBook(from, to)) {
    LOG_ERR("BMV", "Failed to move file: %s -> %s", from.c_str(), to.c_str());
    rollBackState(oldMetadata, newMetadata, metadataMoved);
    rollBackState(oldCache, newCache, cacheMoved);
    return false;
  }
  sleepImageChanged(from.c_str());
  sleepImageChanged(to.c_str());
  if (oldCache.empty()) return true;

  const auto movedCover = [&](const std::string& cover) {
    return cacheMoved && cover.rfind(oldCache + "/", 0) == 0 ? newCache + cover.substr(oldCache.size()) : cover;
  };
  RECENT_BOOKS.updatePath(from, to, oldCache, newCache);
  // A file transfer can release the statistics from memory. Their entries are
  // matched by content then, and take the new path when the book is opened.
  if (!READING_STATS.isReleasedForNetwork()) {
    std::string cover;
    if (const auto* book = READING_STATS.findBook(from)) cover = movedCover(book->coverBmpPath);
    READING_STATS.updateBookPath(from, to, "", "", cover, bookId);
  }
  std::string favoriteCover;
  for (const auto& book : FAVORITES.getBooks()) {
    if (book.path == from || book.bookId == bookId) {
      favoriteCover = movedCover(book.coverBmpPath);
      break;
    }
  }
  FAVORITES.updateBookPath(from, to, "", "", favoriteCover, bookId);
  if (APP_STATE.openEpubPath == from) {
    APP_STATE.openEpubPath = to;
    if (!APP_STATE.saveToFile()) LOG_ERR("BMV", "Failed to save the moved open-book path");
  }
  return true;
}
