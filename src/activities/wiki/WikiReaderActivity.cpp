#include "WikiReaderActivity.h"

#include <Arduino.h>
#include <FontCacheManager.h>
#include <GfxRenderer.h>
#include <HalDisplay.h>
#include <HalGPIO.h>
#include <I18n.h>
#include <Logging.h>
#include <PerfLog.h>

#include <algorithm>
#include <cstdlib>

#include "CrossPointSettings.h"
#include "Epub/hyphenation/Hyphenator.h"
#include "WikiListActivity.h"
#include "WikiPictureActivity.h"
#include "WikiTableActivity.h"
#include "activities/reader/ReaderUtils.h"
#include "activities/util/KeyboardEntryActivity.h"
#include "components/UITheme.h"
#include "fontIds.h"
#include "fork/ReaderLightControls.h"

namespace {
constexpr const char* TAG = "WIKI";
}

WikiReaderActivity::WikiReaderActivity(GfxRenderer& renderer, MappedInputManager& mappedInput,
                                       std::shared_ptr<WikiSession> session, Target start, std::vector<WikiPlace> trail)
    : Activity("WikiReader", renderer, mappedInput),
      session_(std::move(session)),
      start_(start),
      trail_(std::move(trail)) {}

WikiReaderActivity::~WikiReaderActivity() = default;

void WikiReaderActivity::onEnter() {
  Activity::onEnter();
  pagesUntilFullRefresh_ = SETTINGS.getRefreshFrequency();
  // The wiki's own orientation (Settings > Reader > Orientation (Wiki)),
  // put back on exit. Before computeViewport: it decides the page size.
  savedOrientation_ = renderer.getOrientation();
  ReaderUtils::applyOrientation(renderer, SETTINGS.wikiOrientation);
  computeViewport();
  // Hyphenation patterns for the archive's language.
  Hyphenator::setPreferredLanguage(session_->archive().metaValue("language"));
  RenderLock lock(*this);
  open(start_);
  ReaderUtils::requestReaderUiTransitionRefresh(renderer);
  requestUpdate();
}

void WikiReaderActivity::onExit() {
  remember();
  pixmaps_.clear();
  layout_.reset();
  renderer.setOrientation(savedOrientation_);
  Activity::onExit();
}

void WikiReaderActivity::computeViewport() {
  int top = 0, right = 0, bottom = 0, left = 0;
  renderer.getOrientedViewableTRBL(&top, &right, &bottom, &left);
  top += SETTINGS.screenMargin;
  left += SETTINGS.screenMargin;
  right += SETTINGS.screenMargin;
  bottom += std::max<int>(SETTINGS.screenMargin, UITheme::getInstance().getStatusBarHeight());
  marginTop_ = top;
  marginLeft_ = left;
  viewW_ = renderer.getScreenWidth() - left - right;
  viewH_ = renderer.getScreenHeight() - top - bottom;
  style_ = wiki::TextStyle::fromSettings(renderer);
}

WikiPlace WikiReaderActivity::here() const {
  WikiPlace p;
  p.article = article_;
  if (layout_ && pageIndex_ < static_cast<int>(pages_.size())) {
    p.pos = layout_->bodyPos(pages_[pageIndex_]);
    p.line = pages_[pageIndex_].line;
  }
  return p;
}

void WikiReaderActivity::remember() {
  if (article_ == xwa::NO_ARTICLE || failed_) return;
  WikiMemory& m = session_->memory();
  m.resume = here();
  m.trail = trail_;
  session_->saveMemory();
}

bool WikiReaderActivity::open(const Target& target) {
  aheadIndex_ = -1;
  perflog::Scope timing("wiki.article", static_cast<int32_t>(target.place.article));
  failed_ = false;
  pixmaps_.clear();
  pixmapsReady_ = false;
  page_.clear();
  layout_.reset();
  if (target.place.article != article_) {
    // Matches belong to the article they were found in.
    find_.clear();
    findHits_.clear();
    findIndex_ = -1;
  }
  article_ = target.place.article;
  xwa::StreamReader r;
  if (!r.open(session_->archive(), article_) || !xwa::readHeader(r, header_)) {
    LOG_ERR(TAG, "Article %u could not be read", static_cast<unsigned>(article_));
    failed_ = true;
    return false;
  }
  // Where to start: a saved place, a section, or a named place.
  uint32_t pos = target.place.pos;
  uint32_t line = target.place.line;
  if (target.byAnchor || target.bySection) {
    int section = static_cast<int>(target.place.pos);
    if (target.byAnchor) section = std::max(0, xwa::findPlace(header_, target.place.pos));
    pos = section > 0 && section <= static_cast<int>(header_.toc.size()) ? header_.toc[section - 1].pos : 0;
    line = 0;
  }
  layout_.reset(new (std::nothrow) wiki::Layout(renderer, *session_, article_, header_, style_,
                                                static_cast<int16_t>(viewW_), static_cast<int16_t>(viewH_)));
  if (!layout_) {
    failed_ = true;
    return false;
  }
  pages_.clear();
  pages_.push_back(layout_->first());
  counted_ = false;
  // Lay out pages up to the one holding the place; the rest are counted
  // while the reader reads.
  int index = 0;
  for (;;) {
    wiki::Page tmp;
    wiki::Cursor next;
    if (!layout_->page(pages_.back(), tmp, next) || next.end) {
      counted_ = true;
      break;
    }
    const uint32_t nextPos = layout_->bodyPos(next);
    if (nextPos > pos || (nextPos == pos && next.line > line)) break;
    pages_.push_back(next);
    index = static_cast<int>(pages_.size()) - 1;
  }
  session_->noteRead(article_);
  showPage(index);
  return !failed_;
}

void WikiReaderActivity::showPage(int index) {
  perflog::Scope timing("wiki.page", index);
  pageIndex_ = std::max(0, std::min(index, static_cast<int>(pages_.size()) - 1));
  pixmaps_.clear();
  pixmapsReady_ = false;
  matchBarsReady_ = false;
  wiki::Cursor next;
  if (pageIndex_ == aheadIndex_ && layout_) {
    // Laid out ahead while the page before was read.
    page_ = std::move(ahead_);
    next = aheadNext_;
  } else if (!layout_ || !layout_->page(pages_[pageIndex_], page_, next)) {
    failed_ = true;
    return;
  }
  aheadIndex_ = -1;
  // The page's end is the next page's start: record it if it is new.
  if (pageIndex_ + 1 == static_cast<int>(pages_.size())) {
    if (next.end) {
      counted_ = true;
    } else {
      pages_.push_back(next);
    }
  }
}

void WikiReaderActivity::prepareAhead() {
  const int index = pageIndex_ + 1;
  aheadIndex_ = index;  // tried, whatever the outcome
  ahead_.clear();
  if (!layout_->page(pages_[index], ahead_, aheadNext_)) {
    aheadIndex_ = -2;
    return;
  }
  auto* fcm = renderer.getFontCacheManager();
  if (!fcm) return;
  const uint32_t started = millis();
  auto scope = fcm->createPrewarmScope();
  for (const auto& it : ahead_.items) {
    if (it.kind != wiki::DrawItem::Text) continue;
    fcm->recordText(ahead_.text.c_str() + it.a, style_.id[it.font], static_cast<EpdFontFamily::Style>(it.style));
  }
  scope.endScanAndPrewarm();
  perflog::add("wiki.ahead", started, millis() - started, index);
}

bool WikiReaderActivity::paginateOne() {
  if (counted_ || !layout_) return false;
  wiki::Page tmp;
  wiki::Cursor next;
  const uint32_t started = millis();
  const bool laid = layout_->page(pages_.back(), tmp, next);
  // Timing log: background page counting that held the screen for long.
  const uint32_t took = millis() - started;
  if (took >= 150) perflog::add("wiki.count", started, took, static_cast<int32_t>(pages_.size()));
  if (!laid || next.end) {
    counted_ = true;
  } else {
    pages_.push_back(next);
  }
  return true;
}

bool WikiReaderActivity::turn(int delta) {
  if (failed_ || !layout_) return false;
  const int target = pageIndex_ + delta;
  if (target < 0 || target >= static_cast<int>(pages_.size())) return false;
  showPage(target);
  return true;
}

void WikiReaderActivity::follow(uint32_t article, uint32_t place, bool anchored) {
  RenderLock lock(*this);
  trail_.push_back(here());
  if (trail_.size() > WikiMemory::MAX_TRAIL) trail_.erase(trail_.begin());
  Target t;
  t.place.article = article;
  t.place.pos = place;
  t.byAnchor = anchored;
  t.bySection = !anchored;
  open(t);
  requestUpdate();
}

void WikiReaderActivity::goBack() {
  if (trail_.empty()) {
    finish();
    return;
  }
  RenderLock lock(*this);
  Target t;
  t.place = trail_.back();
  trail_.pop_back();
  open(t);
  requestUpdate();
}

// ------------------------------------------------------------------ input

bool WikiReaderActivity::handleTap(int x, int y) {
  const int px = x - marginLeft_;
  const int py = y - marginTop_;
  const wiki::HitArea* best = nullptr;
  for (const auto& a : page_.areas) {
    if (py < a.y || py >= a.y + a.h) continue;
    if (px >= a.x && px < a.x + a.w) {
      best = &a;
      break;
    }
    // A little slack around links for fingers, unless the tap is on another.
    if (!best && a.kind == wiki::HitArea::Link && px >= a.x - 4 && px < a.x + a.w + 4) best = &a;
  }
  if (!best) return false;
  switch (best->kind) {
    case wiki::HitArea::Link:
      follow(best->target, best->place, best->anchored);
      return true;
    case wiki::HitArea::Table:
      openTable(best->target);
      return true;
    case wiki::HitArea::Picture:
      openPicture(best->target);
      return true;
    case wiki::HitArea::Sidebar:
      openSidebar(best->target);
      return true;
  }
  return false;
}

void WikiReaderActivity::loop() {
  if (readerlight::handleEdgeSlide(mappedInput, renderer)) return;

  switch (mappedInput.homeButtonAction()) {
    case HomeButtonAction::ReaderMenu:
    case HomeButtonAction::Confirm:
      openMenu();
      return;
    case HomeButtonAction::Footnotes:
      openLinks();
      return;
    case HomeButtonAction::Refresh:
      forceFullRefresh_ = true;
      requestUpdate();
      return;
    default:
      break;
  }

  // Back: the previous article, or out of the reader. Held: out at once.
  // The edge swipe does the same when Settings > Controls > Back Swipe Goes
  // Back in Wiki is on (the default); off, it is ignored here.
  if (mappedInput.wasBackGesture()) {
    if (SETTINGS.wikiEdgeBack) {
      goBack();
      return;
    }
  } else {
    if (mappedInput.wasLongPressed(MappedInputManager::Button::Back, ReaderUtils::GO_BACK_OR_HOME_MS)) {
      finish();
      return;
    }
    if (mappedInput.wasReleased(MappedInputManager::Button::Back)) {
      goBack();
      return;
    }
  }
  if (mappedInput.wasReleased(MappedInputManager::Button::Confirm)) {
    openMenu();
    return;
  }

  // A tap on a link, table or picture comes before page turns and the menu.
  int tx = 0;
  int ty = 0;
  if (mappedInput.hasTouch() && mappedInput.wasScreenTapped(tx, ty) && handleTap(tx, ty)) return;

  if (ReaderUtils::isTouchMenuGesture(renderer, mappedInput) || ReaderUtils::isTouchMenuTap(renderer, mappedInput)) {
    openMenu();
    return;
  }

  const auto touch =
      ReaderUtils::detectTouchPageTurn(renderer, mappedInput, false, SETTINGS.wikiPageSwipeVertical != 0 ? 1 : 0);
  auto [prev, next, fromTilt] = ReaderUtils::detectPageTurn(mappedInput);
  (void)fromTilt;
  prev = prev || touch.prev;
  next = next || touch.next;
  if (prev || next) {
    RenderLock lock(*this);
    if (turn(next ? 1 : -1)) requestUpdate();
    return;
  }

  // Idle, once the page is on screen: lay out the next page and load its
  // letters from an SD-card font, so turning to it waits for neither (the
  // book reader does the same).
  if (aheadIndex_ != pageIndex_ + 1 && !failed_ && layout_ && pageIndex_ + 1 < static_cast<int>(pages_.size()) &&
      lastRenderMs_ != 0 && millis() - lastRenderMs_ > 400) {
    // Only when the screen is free: a page still drawing is not waited for.
    RenderLock lock(RenderLock::Mode::Try);
    if (lock.ownsLock()) {
      prepareAhead();
      return;
    }
  }

  // Idle: count one more page, so the page total is known soon. Not while a
  // page is drawing: waiting for it would leave taps and buttons unread.
  if (!counted_) {
    RenderLock lock(RenderLock::Mode::Try);
    if (lock.ownsLock()) paginateOne();
  }
}

// ------------------------------------------------------------------ menus

void WikiReaderActivity::openMenu() {
  std::vector<WikiRow> rows;
  auto add = [&rows](const char* label, int64_t id, std::string subtitle = {}) {
    WikiRow r;
    r.label = label;
    r.subtitle = std::move(subtitle);
    r.id = id;
    rows.push_back(std::move(r));
  };
  if (!header_.toc.empty()) add(tr(STR_WIKI_CONTENTS), ACT_CONTENTS);
  // The article's sidebars ("Part of a series on ..."), by title.
  for (size_t i = 0; i < header_.sidebars.size() && i < 50; i++) {
    add(header_.sidebars[i].title.c_str(), ACT_SIDEBAR + static_cast<int64_t>(i));
  }
  add(tr(STR_WIKI_FIND), ACT_FIND);
  std::string next;
  if (!findHits_.empty()) {
    next = std::string(tr(STR_WIKI_FIND_NEXT)) + " (" + std::to_string((findIndex_ + 1) % findHits_.size() + 1) + "/" +
           std::to_string(findHits_.size()) + ")";
    add(next.c_str(), ACT_FIND_NEXT);
  }
  if (!find_.empty()) add(tr(STR_WIKI_FIND_CLEAR), ACT_FIND_CLEAR);
  if (!header_.tables.empty()) {
    const std::string tables = std::string(tr(STR_WIKI_TABLES)) + " (" + std::to_string(header_.tables.size()) + ")";
    add(tables.c_str(), ACT_TABLES);
  }
  bool links = false;
  for (const auto& a : page_.areas) links = links || a.kind == wiki::HitArea::Link;
  if (links) add(tr(STR_WIKI_LINKS), ACT_LINKS);
  add(tr(STR_WIKI_SEARCH), ACT_SEARCH);
  if (!trail_.empty()) {
    std::string title;
    session_->archive().title(trail_.back().article, title);
    add(tr(STR_WIKI_PREVIOUS), ACT_BACK, title);
  }
  add(tr(STR_WIKI_RECENT), ACT_RECENT);
  add(tr(STR_WIKI_RANDOM), ACT_RANDOM);
  add(tr(STR_WIKI_HOME), ACT_HOME);
  startActivityForResult(std::make_unique<WikiListActivity>(renderer, mappedInput, header_.title, std::move(rows)),
                         [this](const ActivityResult& result) {
                           if (result.isCancelled) return;
                           const auto* chosen = std::get_if<IntervalResult>(&result.data);
                           if (!chosen) return;
                           // Back from a list opened here comes back here.
                           fromMenu_ = true;
                           switch (static_cast<int64_t>(chosen->value)) {
                             case ACT_CONTENTS:
                               openContents();
                               break;
                             case ACT_LINKS:
                               openLinks();
                               break;
                             case ACT_SEARCH:
                               openSearch();
                               break;
                             case ACT_BACK:
                               goBack();
                               break;
                             case ACT_RECENT:
                               openRecent();
                               break;
                             case ACT_RANDOM: {
                               const uint32_t n = session_->archive().articleCount();
                               if (n > 0) follow(static_cast<uint32_t>(random(static_cast<long>(n))), 0, false);
                               break;
                             }
                             case ACT_HOME:
                               setResult(WikiHomeResult{});
                               finish();
                               break;
                             case ACT_TABLES:
                               openTables();
                               break;
                             case ACT_FIND:
                               openFind();
                               break;
                             case ACT_FIND_NEXT:
                               showMatch(findIndex_ + 1);
                               break;
                             case ACT_FIND_CLEAR:
                               clearFind();
                               break;
                             default:
                               if (chosen->value >= ACT_SIDEBAR) {
                                 openSidebar(static_cast<uint32_t>(chosen->value - ACT_SIDEBAR));
                               }
                               break;
                           }
                           fromMenu_ = false;
                         });
}

void WikiReaderActivity::openContents() {
  const bool menu = takeFromMenu();
  std::vector<WikiRow> rows;
  WikiRow top;
  top.label = header_.title;
  top.id = 0;
  rows.push_back(top);
  int current = 0;
  const uint32_t pos = page_.startPos;
  for (size_t i = 0; i < header_.toc.size(); i++) {
    const auto& e = header_.toc[i];
    WikiRow r;
    // Subsections indented under their sections.
    const int depth = std::max(0, e.level - 2);
    r.label = std::string(static_cast<size_t>(depth) * 3, ' ') + e.text;
    r.id = static_cast<int64_t>(i + 1);
    rows.push_back(std::move(r));
    if (e.pos <= pos) current = static_cast<int>(i + 1);
  }
  startActivityForResult(
      std::make_unique<WikiListActivity>(renderer, mappedInput, tr(STR_WIKI_CONTENTS), std::move(rows), current),
      [this, menu](const ActivityResult& result) {
        if (result.isCancelled) {
          if (menu) openMenu();
          return;
        }
        const auto* chosen = std::get_if<IntervalResult>(&result.data);
        if (!chosen) return;
        RenderLock lock(*this);
        const uint32_t section = chosen->value;
        const uint32_t pos = section > 0 && section <= header_.toc.size() ? header_.toc[section - 1].pos : 0;
        // The page holding the section: count pages up to it.
        int index = 0;
        for (size_t i = 0;; i++) {
          if (i + 1 >= pages_.size() && !paginateOne()) break;
          if (i + 1 >= pages_.size()) break;
          if (layout_->bodyPos(pages_[i + 1]) > pos) break;
          index = static_cast<int>(i + 1);
        }
        showPage(index);
      });
}

void WikiReaderActivity::openLinks() {
  const bool menu = takeFromMenu();
  std::vector<WikiRow> rows;
  std::vector<const wiki::HitArea*> targets;
  const wiki::HitArea* last = nullptr;
  for (const auto& a : page_.areas) {
    if (a.kind != wiki::HitArea::Link) continue;
    // A link that wraps has an area on each line. The cells of an infobox
    // number their links separately, so the group alone does not tell.
    const bool same = last && a.group == last->group && a.target == last->target && a.place == last->place;
    last = &a;
    if (same) continue;
    WikiRow r;
    std::string title;
    session_->archive().title(a.target, title);
    if (a.target == article_ && !a.anchored && a.place > 0 && a.place <= header_.toc.size()) {
      title = header_.toc[a.place - 1].text;
    }
    r.label = title;
    r.id = static_cast<int64_t>(targets.size());
    targets.push_back(&a);
    rows.push_back(std::move(r));
  }
  if (rows.empty()) return;
  // Copies: the page may be laid out again before the result arrives.
  std::vector<wiki::HitArea> chosen;
  for (const auto* t : targets) chosen.push_back(*t);
  startActivityForResult(std::make_unique<WikiListActivity>(renderer, mappedInput, tr(STR_WIKI_LINKS), std::move(rows)),
                         [this, chosen, menu](const ActivityResult& result) {
                           if (result.isCancelled) {
                             if (menu) openMenu();
                             return;
                           }
                           const auto* pick = std::get_if<IntervalResult>(&result.data);
                           if (!pick || pick->value >= chosen.size()) return;
                           const auto& a = chosen[pick->value];
                           follow(a.target, a.place, a.anchored);
                         });
}

void WikiReaderActivity::openSearch() {
  const bool menu = takeFromMenu();
  if (!search_) search_.reset(new (std::nothrow) WikiSearch(session_));
  if (!search_) return;
  auto keyboard = std::make_unique<KeyboardEntryActivity>(renderer, mappedInput, session_->title(), "", 0);
  keyboard->setSuggestions(search_.get());
  startActivityForResult(std::move(keyboard), [this, menu](const ActivityResult& result) {
    if (result.isCancelled) {
      if (menu) openMenu();
      return;
    }
    const auto* kb = std::get_if<KeyboardResult>(&result.data);
    if (!kb) return;
    if (kb->suggestion >= 0 && kb->suggestion < search_->count()) {
      const xwa::Hit h = search_->hit(kb->suggestion);
      follow(h.article, h.hasAnchor() ? h.anchor : 0, h.hasAnchor());
      return;
    }
    if (kb->text.empty()) return;
    std::vector<WikiRow> rows;
    search_->listAll(kb->text, rows, listHits_);
    startActivityForResult(std::make_unique<WikiListActivity>(
                               renderer, mappedInput, kb->text, std::move(rows), 1,
                               [this](std::vector<WikiRow>& more) { return search_->listMore(more, listHits_); }),
                           [this, menu](const ActivityResult& r) {
                             if (r.isCancelled) {
                               if (menu) openMenu();
                               return;
                             }
                             const auto* pick = std::get_if<IntervalResult>(&r.data);
                             if (!pick || pick->value >= listHits_.size()) return;
                             const xwa::Hit h = listHits_[pick->value];
                             follow(h.article, h.hasAnchor() ? h.anchor : 0, h.hasAnchor());
                           });
  });
}

void WikiReaderActivity::openRecent() {
  const bool menu = takeFromMenu();
  std::vector<WikiRow> rows;
  for (const uint32_t a : session_->memory().recent) {
    WikiRow r;
    if (!session_->archive().title(a, r.label)) continue;
    r.id = a;
    rows.push_back(std::move(r));
  }
  startActivityForResult(
      std::make_unique<WikiListActivity>(renderer, mappedInput, tr(STR_WIKI_RECENT), std::move(rows)),
      [this, menu](const ActivityResult& result) {
        if (result.isCancelled) {
          if (menu) openMenu();
          return;
        }
        if (const auto* pick = std::get_if<IntervalResult>(&result.data)) follow(pick->value, 0, false);
      });
}

void WikiReaderActivity::openSidebar(uint32_t index) {
  const bool menu = takeFromMenu();
  if (header_.sidebars.empty()) return;
  if (index >= header_.sidebars.size()) {
    if (header_.sidebars.size() == 1) {
      index = 0;
    } else {
      // Several: choose one first.
      std::vector<WikiRow> rows;
      for (size_t i = 0; i < header_.sidebars.size(); i++) {
        WikiRow r;
        r.label = header_.sidebars[i].title;
        r.id = static_cast<int64_t>(i);
        rows.push_back(std::move(r));
      }
      startActivityForResult(std::make_unique<WikiListActivity>(renderer, mappedInput, header_.title, std::move(rows)),
                             [this, menu](const ActivityResult& result) {
                               if (result.isCancelled) {
                                 if (menu) openMenu();
                                 return;
                               }
                               if (const auto* chosen = std::get_if<IntervalResult>(&result.data)) {
                                 fromMenu_ = menu;
                                 openSidebar(static_cast<uint32_t>(chosen->value));
                               }
                             });
      return;
    }
  }
  xwa::StreamReader r;
  std::vector<xwa::SidebarGroup> groups;
  if (!r.open(session_->archive(), article_) || !xwa::readSidebar(r, header_, index, groups)) return;
  // Headings as rows that do nothing; each link a row that opens it.
  auto links = std::make_shared<std::vector<xwa::SidebarLink>>();
  std::vector<WikiRow> rows;
  for (auto& g : groups) {
    if (!g.heading.empty()) {
      WikiRow h;
      h.label = g.heading;
      h.header = true;
      rows.push_back(std::move(h));
    }
    for (auto& l : g.links) {
      WikiRow row;
      row.label = l.label;
      row.id = static_cast<int64_t>(links->size());
      rows.push_back(std::move(row));
      links->push_back(std::move(l));
    }
  }
  startActivityForResult(
      std::make_unique<WikiListActivity>(renderer, mappedInput, header_.sidebars[index].title, std::move(rows)),
      [this, links, menu](const ActivityResult& result) {
        if (result.isCancelled) {
          if (menu) openMenu();
          return;
        }
        const auto* chosen = std::get_if<IntervalResult>(&result.data);
        if (!chosen || chosen->value >= links->size()) return;
        const xwa::SidebarLink& l = (*links)[chosen->value];
        follow(l.article, l.place, l.anchored);
      });
}

void WikiReaderActivity::openFind() {
  const bool menu = takeFromMenu();
  auto keyboard = std::make_unique<KeyboardEntryActivity>(renderer, mappedInput, tr(STR_WIKI_FIND), "", 0);
  startActivityForResult(std::move(keyboard), [this, menu](const ActivityResult& result) {
    if (result.isCancelled) {
      if (menu) openMenu();
      return;
    }
    const auto* kb = std::get_if<KeyboardResult>(&result.data);
    if (!kb) return;
    runFind(kb->text);
    std::vector<WikiRow> rows;
    for (size_t i = 0; i < findHits_.size(); i++) {
      WikiRow row;
      row.label = findHits_[i].snippet;
      row.id = static_cast<int64_t>(i);
      rows.push_back(std::move(row));
    }
    if (rows.empty()) {
      WikiRow none;
      none.label = tr(STR_WIKI_NO_MATCHES);
      rows.push_back(std::move(none));
    }
    std::string title = kb->text;
    if (!findHits_.empty()) title += " (" + std::to_string(findHits_.size()) + ")";
    startActivityForResult(std::make_unique<WikiListActivity>(renderer, mappedInput, title, std::move(rows)),
                           [this, menu](const ActivityResult& r) {
                             if (r.isCancelled) {
                               if (menu) openMenu();
                               return;
                             }
                             if (const auto* pick = std::get_if<IntervalResult>(&r.data))
                               showMatch(static_cast<int>(pick->value));
                           });
  });
}

void WikiReaderActivity::runFind(const std::string& text) {
  RenderLock lock(*this);
  matchBarsReady_ = false;
  findHits_.clear();
  findIndex_ = -1;
  // The needle: folded, its spaces collapsed and trimmed.
  std::string needle;
  for (const char c : wiki::foldForFind(text)) {
    if (c == ' ' && (needle.empty() || needle.back() == ' ')) continue;
    needle += c;
  }
  while (!needle.empty() && needle.back() == ' ') needle.pop_back();
  find_ = needle;
  if (needle.empty()) return;
  constexpr size_t MAX_HITS = 200;
  xwa::StreamReader r;
  if (!r.open(session_->archive(), article_) || !r.seek(header_.bodyStart)) return;
  xwa::BlockItem b;
  for (int guard = 0; guard < 200000 && findHits_.size() < MAX_HITS; guard++) {
    if (!xwa::readBlock(r, header_.bodyEnd(), b) || b.op == 0) break;
    if (b.runLen > 0) {
      const std::string original = wiki::runText(r, b.runPos, b.runLen, 32768);
      const std::string hay = wiki::foldForFind(original);
      uint32_t nth = 0;
      for (size_t at = wiki::findFolded(hay, needle); at != std::string::npos && findHits_.size() < MAX_HITS;
           at = wiki::findFolded(hay, needle, at + 1), nth++) {
        // A line of context around the match, cut at character boundaries.
        size_t from = at > 40 ? at - 40 : 0;
        while (from > 0 && (static_cast<uint8_t>(original[from]) & 0xC0) == 0x80) from--;
        size_t to = std::min(original.size(), at + needle.size() + 60);
        while (to < original.size() && (static_cast<uint8_t>(original[to]) & 0xC0) == 0x80) to++;
        FindHit hit;
        hit.block = b.start;
        hit.nth = nth;
        hit.snippet = (from > 0 ? "\xE2\x80\xA6" : "") + original.substr(from, to - from) +
                      (to < original.size() ? "\xE2\x80\xA6" : "");
        findHits_.push_back(std::move(hit));
      }
    }
    if (!r.seek(b.next)) break;
  }
}

void WikiReaderActivity::showMatch(int index) {
  if (findHits_.empty() || !layout_) return;
  RenderLock lock(*this);
  findIndex_ = ((index % static_cast<int>(findHits_.size())) + static_cast<int>(findHits_.size())) %
               static_cast<int>(findHits_.size());
  const FindHit& hit = findHits_[findIndex_];
  // The last page that starts at or before a line of the match's block:
  // counts pages up to it.
  auto pageOf = [&](uint32_t line) {
    size_t page = 0;
    for (;;) {
      if (page + 1 >= pages_.size() && !paginateOne()) break;
      if (page + 1 >= pages_.size()) break;
      const wiki::Cursor& c = pages_[page + 1];
      if (c.block > hit.block || (c.block == hit.block && c.line > line)) break;
      page++;
    }
    return page;
  };
  const int line = std::max(0, layout_->matchLine(pages_[pageOf(0)], hit.block, find_, hit.nth));
  const int target = static_cast<int>(pageOf(static_cast<uint32_t>(line)));
  showPage(target);
  requestUpdate();
}

void WikiReaderActivity::clearFind() {
  RenderLock lock(*this);
  find_.clear();
  findHits_.clear();
  findIndex_ = -1;
  matchBarsReady_ = false;
  requestUpdate();
}

void WikiReaderActivity::openTables() {
  const bool menu = takeFromMenu();
  if (header_.tables.empty()) return;
  xwa::StreamReader r;
  if (!r.open(session_->archive(), article_)) return;
  std::vector<WikiRow> rows;
  for (uint32_t i = 0; i < header_.tables.size(); i++) {
    xwa::TableInfo t;
    WikiRow row;
    char label[48];
    snprintf(label, sizeof(label), "%s %u", tr(STR_WIKI_TABLE), static_cast<unsigned>(i + 1));
    row.label = label;
    if (wiki::readTableBrief(r, header_, i, t)) {
      // The caption, else the first header cells, tell tables apart.
      std::string what = wiki::runText(r, t.captionPos, t.captionLen, 120);
      for (const auto& c : t.cells) {
        if (!what.empty() || c.row != 0) break;
        what = wiki::runText(r, c.runPos, c.runLen, 60);
      }
      if (!what.empty()) row.label += ": " + what;
      row.value = std::to_string(t.rows) + " \xC3\x97 " + std::to_string(t.cols);
    }
    row.id = static_cast<int64_t>(i);
    rows.push_back(std::move(row));
  }
  startActivityForResult(
      std::make_unique<WikiListActivity>(renderer, mappedInput, tr(STR_WIKI_TABLES), std::move(rows)),
      [this, menu](const ActivityResult& result) {
        if (result.isCancelled) {
          if (menu) openMenu();
          return;
        }
        if (const auto* chosen = std::get_if<IntervalResult>(&result.data)) openTable(chosen->value);
      });
}

void WikiReaderActivity::openTable(uint32_t index) {
  startActivityForResult(std::make_unique<WikiTableActivity>(renderer, mappedInput, session_, article_, index),
                         [this](const ActivityResult& result) {
                           if (result.isCancelled) return;
                           if (const auto* link = std::get_if<WikiLinkResult>(&result.data)) {
                             follow(link->article, link->place, link->anchored);
                           }
                         });
}

void WikiReaderActivity::openPicture(uint32_t image) {
  startActivityForResult(std::make_unique<WikiPictureActivity>(renderer, mappedInput, session_, image),
                         [](const ActivityResult&) {});
}

// ------------------------------------------------------------------ drawing

void WikiReaderActivity::preparePixmaps() {
  if (!matchBarsReady_) computeMatchBars();
  if (pixmapsReady_) return;
  pixmapsReady_ = true;
  perflog::Scope timing("wiki.pictures", static_cast<int32_t>(page_.items.size()));
  pixmaps_.clear();
  pixmaps_.resize(page_.items.size());
  size_t glyphBytes = 0;
  for (size_t i = 0; i < page_.items.size(); i++) {
    const wiki::DrawItem& it = page_.items[i];
    if (it.kind == wiki::DrawItem::Image) {
      wiki::decodePicture(*session_, it.a, it.w, it.h, pixmaps_[i]);
    } else if (it.kind == wiki::DrawItem::Formula) {
      wiki::renderFormula(*session_, article_, it.a, it.b, it.w, it.h, pixmaps_[i]);
    } else if (it.kind == wiki::DrawItem::Glyphs) {
      // Rasterised once while memory allows; past that, drawn afresh in
      // every pass (slower, but needs no memory).
      const size_t bytes = wiki::glyphRunBytes(style_.em[it.font], it.w, it.h);
      if (glyphBytes + bytes > GLYPH_PIXMAP_BUDGET) continue;
      glyphBytes += bytes;
      wiki::renderGlyphRun(*session_, page_.text.c_str() + it.a, it.b, style_.em[it.font], style_.ascent[it.font],
                           it.style, style_.tracking, it.w, it.h, pixmaps_[i]);
    }
  }
}

void WikiReaderActivity::drawPage() const {
  const int ox = marginLeft_;
  const int oy = marginTop_;
  for (size_t i = 0; i < page_.items.size(); i++) {
    const wiki::DrawItem& it = page_.items[i];
    switch (it.kind) {
      case wiki::DrawItem::Text:
        renderer.drawText(style_.id[it.font], ox + it.x, oy + it.y, page_.text.c_str() + it.a, true,
                          static_cast<EpdFontFamily::Style>(it.style), BidiUtils::BidiBaseDir::AUTO, style_.tracking);
        break;
      case wiki::DrawItem::Fill:
        renderer.fillRect(ox + it.x, oy + it.y, it.w, it.h, true);
        break;
      case wiki::DrawItem::Frame:
        renderer.drawRect(ox + it.x, oy + it.y, it.w, it.h, true);
        break;
      case wiki::DrawItem::Glyphs:
        if (i < pixmaps_.size() && pixmaps_[i].valid()) {
          const int pad = wiki::glyphRunPad(style_.em[it.font]);
          pixmaps_[i].draw(renderer, ox + it.x - pad, oy + it.y - pad);
        } else {
          wiki::drawGlyphRun(renderer, *session_, page_.text.c_str() + it.a, it.b, style_.em[it.font],
                             style_.ascent[it.font], it.style, style_.tracking, ox + it.x, oy + it.y, it.w, it.h);
        }
        break;
      case wiki::DrawItem::Image:
      case wiki::DrawItem::Formula:
        if (i < pixmaps_.size() && pixmaps_[i].valid()) {
          pixmaps_[i].draw(renderer, ox + it.x, oy + it.y);
        } else if (it.kind == wiki::DrawItem::Image) {
          // A picture that could not be shown keeps its place.
          renderer.drawRect(ox + it.x, oy + it.y, it.w, it.h, true);
        }
        break;
    }
  }
  drawMatches();
}

bool WikiReaderActivity::pageHasPictures() const {
  for (const auto& it : page_.items) {
    if (it.kind == wiki::DrawItem::Image && it.flags != xwa::image_kind::ICON) return true;
  }
  return false;
}

// Pages with pictures go out as the book reader sends them: a plain base
// refresh, then the grey pass for the whole page. On panels with the
// absolute grey waveform (the X4 Pro's UC8279) the greys are exact; the
// text anti-aliasing pass alone darkens photos and leaves the last screen
// showing through them. The next page gets a clean refresh.
void WikiReaderActivity::displayPicturePage(bool full) {
  const bool absolute = !gpio.deviceIsX3() && display.getController() == HalDisplay::Controller::UC8279 &&
                        renderer.grayscaleCapabilities(HalDisplay::GrayscaleMode::Absolute).supported();
  const auto mode = full                          ? HalDisplay::FULL_REFRESH
                    : pagesUntilFullRefresh_ <= 1 ? HalDisplay::HALF_REFRESH
                                                  : HalDisplay::FAST_REFRESH;
  pagesUntilFullRefresh_ = 1;
  if (!absolute) {
    renderer.displayBuffer(mode);
    ReaderUtils::renderAntiAliased(renderer, [this]() { drawPage(); });
    return;
  }
  if (!renderer.displayGrayscaleBase(HalDisplay::GrayscaleMode::Absolute, mode)) {
    ReaderUtils::displayWithRefreshCycle(renderer, pagesUntilFullRefresh_, full);
    return;
  }
  // The absolute planes hold the whole screen: they start white (not 0x00,
  // which is black in this encoding) and get the status bar too.
  if (!renderer.storeBwBuffer()) {
    renderer.setRenderMode(GfxRenderer::BW);
    return;
  }
  renderer.clearScreen(0xFF);
  renderer.setRenderMode(GfxRenderer::GRAYSCALE_LSB);
  drawPage();
  drawStatusBar();
  renderer.copyGrayscaleLsbBuffers();
  renderer.clearScreen(0xFF);
  renderer.setRenderMode(GfxRenderer::GRAYSCALE_MSB);
  drawPage();
  drawStatusBar();
  renderer.copyGrayscaleMsbBuffers();
  renderer.displayGrayBuffer();
  renderer.setRenderMode(GfxRenderer::BW);
  renderer.restoreBwBuffer();
}

void WikiReaderActivity::computeMatchBars() {
  matchBarsReady_ = true;
  matchBars_.clear();
  if (find_.empty()) return;
  // The page's words in order, as Find compares text, and where each one is.
  std::string all;
  std::vector<std::pair<size_t, size_t>> spans(page_.items.size(), {0, 0});
  for (size_t i = 0; i < page_.items.size(); i++) {
    const wiki::DrawItem& it = page_.items[i];
    if (!it.hasText()) continue;
    spans[i] = {all.size(), all.size() + it.b};
    all.append(page_.text.c_str() + it.a, it.b);
    all += ' ';
  }
  all = wiki::foldForFind(all);
  // The width of the first n bytes of item `it`'s text.
  auto widthOf = [&](const wiki::DrawItem& it, size_t n) -> int {
    if (n == 0) return 0;
    if (n >= it.b) return it.w;
    const std::string part(page_.text.c_str() + it.a, n);
    if (it.kind == wiki::DrawItem::Glyphs) {
      return wiki::measureGlyphRun(*session_, part.data(), part.size(), style_.em[it.font], it.style, style_.tracking);
    }
    return renderer.getTextAdvanceX(style_.id[it.font], part.c_str(), static_cast<EpdFontFamily::Style>(it.style),
                                    style_.tracking);
  };
  // A bar under the matching part of each word a match touches.
  for (size_t at = wiki::findFolded(all, find_); at != std::string::npos; at = wiki::findFolded(all, find_, at + 1)) {
    const size_t end = at + find_.size();
    for (size_t i = 0; i < spans.size(); i++) {
      const auto [from, to] = spans[i];
      if (to <= from || from >= end || to <= at) continue;
      const wiki::DrawItem& it = page_.items[i];
      size_t s = at > from ? at - from : 0;
      size_t e = std::min(end, to) - from;
      // Right-to-left words are drawn reordered: mark the whole word.
      bool rtl = false;
      for (size_t k = 0; k < it.b && !rtl; k++) {
        const auto c = static_cast<uint8_t>(page_.text[it.a + k]);
        rtl = c >= 0xD6 && c <= 0xDB;
      }
      if (rtl) {
        s = 0;
        e = it.b;
      }
      const int x0 = widthOf(it, s);
      const int x1 = widthOf(it, e);
      if (x1 <= x0) continue;
      matchBars_.push_back({static_cast<int16_t>(it.x + x0), static_cast<int16_t>(it.y + style_.ascent[it.font] + 2),
                            static_cast<int16_t>(x1 - x0)});
    }
  }
}

void WikiReaderActivity::drawMatches() const {
  for (const auto& bar : matchBars_) renderer.fillRect(marginLeft_ + bar.x, marginTop_ + bar.y, bar.w, 3, true);
}

void WikiReaderActivity::drawStatusBar() const {
  int total = static_cast<int>(pages_.size());
  if (!counted_ && header_.bodySize > 0) {
    // Until every page is counted: pages so far, scaled by how much of the
    // article they hold, from the furthest point known. A first page that
    // holds only an infobox or a picture says little, so nothing is
    // estimated from under 2% of the article.
    int64_t pages = pageIndex_ + 1;
    uint32_t pos = page_.endPos;
    if (layout_ && pages_.size() > 1) {
      const uint32_t counted = layout_->bodyPos(pages_.back());
      if (counted > pos) {
        pos = counted;
        pages = static_cast<int64_t>(pages_.size()) - 1;
      }
    }
    if (pos >= header_.bodySize / 50 && pos > 0 && pos < header_.bodySize) {
      const int64_t estimate = (pages * header_.bodySize + pos - 1) / pos;
      total = std::max<int>(total, static_cast<int>(std::min<int64_t>(estimate, 9999)));
    }
  }
  const float progress = header_.bodySize ? 100.0f * page_.endPos / header_.bodySize : 100.0f;
  std::string title;
  if (SETTINGS.statusBarSpec().showsTitle()) title = header_.title;
  GUI.drawStatusBar(renderer, std::min(100.0f, progress), pageIndex_ + 1, std::max(total, pageIndex_ + 1), title, 0, 0,
                    true, false, !counted_);
}

void WikiReaderActivity::render(RenderLock&&) {
  // When the screen last settled: idle work waits a little after it.
  struct Settled {
    uint32_t& at;
    ~Settled() { at = millis(); }
  } settled{lastRenderMs_};
  renderer.clearScreen();
  if (failed_ || !layout_) {
    const int y = renderer.getScreenHeight() / 2 - renderer.getLineHeight(UI_12_FONT_ID);
    const auto lines =
        renderer.wrappedText(UI_12_FONT_ID, tr(STR_WIKI_ARTICLE_DAMAGED), renderer.getScreenWidth() - 40, 4);
    for (size_t i = 0; i < lines.size(); i++) {
      renderer.drawCenteredText(UI_12_FONT_ID, y + static_cast<int>(i) * renderer.getLineHeight(UI_12_FONT_ID),
                                lines[i].c_str());
    }
    renderer.displayBuffer(HalDisplay::HALF_REFRESH);
    return;
  }
  preparePixmaps();
  // SD fonts: one pass to collect the page's characters, then load them.
  auto* fcm = renderer.getFontCacheManager();
  if (fcm) {
    auto scope = fcm->createPrewarmScope();
    drawPage();
    drawStatusBar();
    scope.endScanAndPrewarm();
    renderer.clearScreen();
    drawPage();
    drawStatusBar();
    const bool full = forceFullRefresh_;
    forceFullRefresh_ = false;
    if (pageHasPictures() && !renderer.isDarkMode()) {
      displayPicturePage(full);
    } else if (SETTINGS.textAntiAliasing && !renderer.isDarkMode()) {
      ReaderUtils::displayWithRefreshCycle(renderer, pagesUntilFullRefresh_, full);
      ReaderUtils::renderAntiAliased(renderer, [this]() { drawPage(); });
    } else {
      ReaderUtils::displayWithRefreshCycle(renderer, pagesUntilFullRefresh_, full);
    }
    return;
  }
  drawPage();
  drawStatusBar();
  ReaderUtils::displayWithRefreshCycle(renderer, pagesUntilFullRefresh_, forceFullRefresh_);
  forceFullRefresh_ = false;
}
