# CPR-vCodex Wiki Agent Guide

This repository is the owner's own e-reader firmware for **Xteink devices
only**: the **X4 Pro** (ESP32-S3, primary) and the **X4** (ESP32-C3). It
combines three sources and is no longer a plain fork of any of them:

- **CrossPoint Reader** (`crosspoint-reader/crosspoint-reader`): the base.
- **CrossPoint vCodex** (`franssjz/cpr-vcodex`): reading stats, home screen,
  reader extras and many fixes on top of CrossPoint.
- **Offline wiki** (`lib/Xwa`, `src/activities/wiki/`): reads XWA archives
  made by `EpicDomi/xwa-tool` (that repo has its own agent session).

The goal is to take every worthwhile improvement from those projects (and
later from other Xteink firmware), choose the better implementation, and
reimplement where that gives a cleaner codebase. A clean, well-organized tree
matters more than keeping future upstream merges easy.

This file is the always-on map. For task workflows use `.agents/skills/`; for
detail, read only the `agent-docs/` file that applies.

## The owner and how to work with them

- The owner is not a programmer. Explain decisions in plain words, say what
  was tested and what was not, and ask before anything hard to undo.
- Every device test means building, downloading, flashing and trying by hand.
  **Batch changes**; don't send many small builds.
- Do not schedule check-ins (no `send_later` or scheduled tasks).
- Merge pull requests with "Create a merge commit". Work on the branch the
  session names; commit and push only when asked or when a hook requires it.

## Devices and builds

- **X4 Pro first.** The X4 build must keep working, but the X4 Pro must never
  be held back by it. When something that is right for the X4 Pro does not
  fit or work on the X4, drop it from the X4 build or adapt it there.
- Environments: `x4pro`, `x4pro-gh_release`, `x4pro-gh_release_rc` (S3, 8 MB
  app slot, PSRAM); `default`, `gh_release`, `gh_release_rc`, `slim` (C3, about
  380 KB RAM, no PSRAM, 6.25 MB app slot); `simulator*` (host).
- The X4 Pro is dual-core: never pass NULL spinlocks to FreeRTOS critical
  sections, keep the render task pinned, and don't assume single-core ordering.
- Xteink only. Code for other e-readers is removed from `src`, `lib`, the
  build environments and the tests; don't add it back. The `freeink-sdk`
  submodule still carries their board profiles; they cost nothing (the SDK
  compiles only the selected device's drivers).
- The hardware library (`freeink-sdk`) is in scope. It is a working base, not
  something to re-derive: when a change or refinement there would buy us
  something (power, display, input, memory, X4 Pro specifics), suggest it.
  It is CrossPoint's submodule, so changing it means a fork under the owner's
  account that keeps tracking upstream; ask the owner before creating one.

## Flashing and releases (hard rules)

- The owner flashes over USB at https://crosspointreader.com/install. Confirm
  with the owner before changing anything about the flashing method.
- X4 Pro test builds are flashed as the app image only (offset `0x10000`,
  `partitions_x4pro.csv` unchanged). Never ask for a bootloader or partition
  table flash without explaining why and how to recover.
- The owner must not use the on-device OTA updater (vCodex publishes no X4 Pro
  files).
- X4 Pro binaries are CI artifacts only (kept one day). No public X4 Pro
  release, Pages entry or auto-flash manifest without an explicit request, a
  prominent warning about USB-locked units (CrossPoint issue #212) and proof
  on the device.
- X4 users depend on a working update path: never change the running slot,
  partition table, bootloader, settings or recovery behaviour casually. A
  build that compiles is not a hardware test.
- Don't create a repository named like this one under `EpicDomi`.
  `EpicDomi/crosspoint-reader-sw` is an unrelated old project: leave it alone.

## Upstream merges

- Upstream sync is done by merging, step by step, and resolving at the hunk
  level. Where one side barely touched a file, take the other side and
  re-apply the small delta. Record each merge below and in
  `agent-docs/upstream-sync.md`.
- Last merged: CrossPoint `develop` at `36156d4a` (after 2.0.0, `42d58daa`);
  vCodex `6bde1d6` (1.6.5.7 + 3).
- vCodex diverged before the CrossPoint 2.0.0 merge base and rolled back some
  CrossPoint structures (see "Where things live"), so many CrossPoint changes
  have to be ported onto vCodex code rather than merged.

## Decisions already taken (keep them)

- **Reader**: vCodex's `EpubReaderActivity` (a standalone `Activity`), with
  CrossPoint's reader changes ported onto it. `ReaderActivity` is vCodex's
  launcher, not CrossPoint's reader base class.
- **Bluetooth page turner / remotes**: CrossPoint's `BlePageTurner`. Readers
  expose themselves to `ActivityManager` through `RemoteReaderTarget`
  (`src/activities/reader/RemoteReaderTarget.h`) via
  `Activity::remoteReaderTarget()`. A Bluetooth keyboard is the next feature.
- **Dictionary**: CrossPoint's engine (`src/util/Dictionary*`,
  `DictionaryRegistry`, `DictHtmlPages`, `DictionaryDefinitionActivity`) with
  vCodex's lookup history (`DictionaryHistory`) and "did you mean"
  suggestions (`src/util/DictionarySuggest.cpp`) on top.
  `src/activities/reader/DictionaryLookup` is the one place screens open a
  definition from. Word lookups use vCodex's `DictionaryWordSelectActivity`
  (dictionary and wiki); "Look up" on a clipping selection opens it with a
  direct query.
- **Clippings** (CrossPoint's, replacing vCodex's highlights): `ClippingStore`
  (`CLIPPINGS`, one store per book, loaded by the reader), selection in
  `ClipSelectionActivity` (8 pages on the X4 Pro, 3 on the X4; tapping a word
  outside the selection extends it there, also on a later page), list in
  `EpubReaderClippingListActivity`, export to `/My Clippings.txt`. Opening a
  book moves its old vCodex text highlights out of `BookmarkStore` into
  clippings (`LegacyHighlights`); each gets its text position the first time
  its page is shown. `BookmarkStore` now holds page marks only. Apps
  "Highlights" lists each book's clippings and page marks as separate rows.
- **Settings**: values are persisted field by field in `src/JsonSettingsIO.cpp`
  (not CrossPoint's `PersistableStore`). `SettingsList.cpp`
  (`forEachBaseSetting`, CrossPoint's memory-saving form) is the single list
  for the web settings API. The device menu (`SettingsActivity`) keeps
  vCodex's tabs, laid out as CrossPoint's groups: Display, Reader, Controls,
  Network, Apps, System. Big topics open their own page inside a tab
  (`SettingsPage`: sleep screen, touch, power button, library, and each app);
  only the open tab's or page's rows are built. The tab bar slides to keep the
  active tab in view (`tabMinSlotWidth`). A new setting needs
  the field, its JSON load/save lines, a `SettingsList.cpp` entry, a device
  menu row if it belongs there, and its string in `english.yaml`.
- **Book identity**: a rename or move anywhere goes through `src/util/BookMove`,
  which takes along progress, clippings, page marks, statistics and lists.
- **Line spacing**: CrossPoint's percentage model (`ReaderLineSpacing.h`).
- **Fonts**: CrossPoint's font system and SD fonts, with Bookerly kept built
  in. Built-in reader sizes are 10, 12, 14, 16 and 18 pt for Bookerly and
  Noto Sans (`ReaderFontSizes.h`). The X4 build leaves out the built-in Noto
  Sans to fit its flash (`CPR_BUILTIN_SANS=0`, `src/BuiltinFonts.h`); there
  it can be downloaded as an SD font (NotoSansExtended).
- **Reading stats**: vCodex's, offline on the device, keeping sync-on-sleep
  (a sync server comes later).
- **Plugins**: removed (with the CrossPoint develop merge, PR #6). They were
  CrossPoint's declarative SD plugins (catalogs, event web requests, web-UI
  pages). Bespoke integrations are built into the firmware instead. When
  merging CrossPoint later, leave its plugin changes out.

## Where things live

- Wiki: `lib/Xwa` (format reader, host-tested in `test/xwa`), screens in
  `src/activities/wiki/`; hooks into other files stay small. The XWA format is
  defined by xwa-tool's `docs/format-spec-v0.md`; change the reader only with
  the spec and regenerate `test/xwa/data` with `test/xwa/gen`.
- Owner-specific features outside the wiki: `src/fork/` and `lib/PerfLog/`
  (reader light slide, side-button actions, timing log), each hooked with a
  one-line `Fork:` call.
- Web UI: `src/network/html/` (CrossPoint's shared header/footer in
  `shared/`, the EPUB optimizer in `js/epub-optimizer.js`).
- Translations: `lib/I18n/translations/*.yaml`, generated by
  `scripts/gen_i18n.py`. The firmware strips unused strings. Ukrainian and
  Russian are within 1 to 2 KB of the generator's 32 KB per-language limit, so
  widen the offsets before translating many more strings.

## Engineering rules

- Prefer existing patterns. Inspect with `rg` before changing behaviour.
- Device text goes through `tr()`; logs may be plain text.
- The render lock is a plain mutex held for the whole of `render()`. Taking a
  `RenderLock` inside `render()` hangs the device; changing what `render()`
  reads from the main loop needs one (`showPopupMessage` takes it for you).
- Files that must survive a power cut are written beside the old one and
  swapped in with `Storage.replaceFile(tmp, path)`.
- No new heap allocation in render loops, input loops, parser hot paths or
  repeated refresh paths. The X4's network boot must not allocate in
  `SdCardFontSystem::begin` (tested).
- Don't edit generated files by hand when a generator exists.
- No symlinks for `CLAUDE.md`, `AGENTS.md` or skill files.
- No model identifiers in commits, PRs or code. Commits end with the
  attribution lines the session gives.

## Build and test

```bash
~/.platformio/penv/bin/pio run -e x4pro
```

```bash
~/.platformio/penv/bin/pio run -e default
```

```bash
cmake -S test -B build/test -G Ninja -DCMAKE_BUILD_TYPE=Release && cmake --build build/test && ctest --test-dir build/test -j4
```

Format changed C/C++ files with clang-format 21 (`bin/clang-format-fix`); CI
checks it. Known local tooling issues:

- `default` env failing with `No module named 'SCons.Tool.FortranCommon'`:
  pin `pioarduino==6.1.19` in the PlatformIO venv, then clear
  `.pio/libdeps/default` if PlatformIO then fails with `KeyError: 'cwd'`.
- C3 build missing `esp_bt.h` (or other sdkconfig changes not taking effect):
  the cached C3 framework build is stale; remove `.dummy`,
  `sdkconfig.default`, `sdkconfig.defaults` and `.pio/build/default` and
  rebuild (slow once).

The simulator and the wiki smoke test: `agent-docs/simulator.md`.

## Compatibility

`CLAUDE.md` is a short entry point for Claude Code. Shared guidance lives
here, task workflows in `.agents/skills/`, reference material in
`agent-docs/`.
