#pragma once

#include <string>

namespace BookMove {

// Renames or moves a file, and takes along what belongs to it: the book's cache
// (with its cover), clippings and sync details, and its entries in the recent
// books, favourites and reading statistics. Works for any file. Returns false,
// with nothing changed, when the target exists or a step fails.
bool moveFile(const std::string& from, const std::string& to);

}  // namespace BookMove
