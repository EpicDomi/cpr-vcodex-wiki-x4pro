#pragma once

#include <cstddef>

class BookmarkStore;
class Epub;
class Page;
class Section;

// vCodex kept text highlights in the book's BookmarkStore, matched to the page
// by their text. Clippings replaced them: opening a book moves its highlights
// into the clipping store, and the reader then finds each one's exact text
// position the first time its page is shown.
namespace legacyHighlights {

// Moves the book's text highlights into CLIPPINGS (also appending each one to
// "My Clippings.txt") and removes them from the bookmark store. A highlight the
// clipping store cannot take stays where it is for the next attempt. Returns
// how many moved.
size_t migrate(BookmarkStore& bookmarks, Epub& epub);

// Gives converted highlights that belong on this page their source offsets, so
// the page shades them from now on. Matches the saved text on this page and the
// next one; a match must start on this page and be the only one. Returns true
// when a clipping was anchored.
bool anchorOnPage(Section& section, int spineIndex, const Page& page);

}  // namespace legacyHighlights
