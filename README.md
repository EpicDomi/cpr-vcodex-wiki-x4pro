# CPR-vCodex Wiki

E-reader firmware for the **Xteink X4 Pro** and **Xteink X4**, combining three
projects:

- [CrossPoint Reader](https://github.com/crosspoint-reader/crosspoint-reader):
  the base (reading engine, fonts, screens, file transfer).
- [CPR-vCodex](https://github.com/franssjz/cpr-vcodex): reading statistics, the
  configurable Home and Apps screens, flashcards and many reader extras.
- An **offline wiki reader**: articles, tables, pictures and search from one
  archive file on the SD card, made with
  [xwa-tool](https://github.com/EpicDomi/xwa-tool).

It is a personal build. There are no public releases, and it is not affiliated
with Xteink.

| Device | Chip | Build | State |
|---|---|---|---|
| Xteink X4 Pro | ESP32-S3, 8 MB extra memory, touch | `x4pro` | main device |
| Xteink X4 | ESP32-C3, about 380 KB memory, buttons | `default` | kept working; a few features are left out |
| Xteink X3 | ESP32-C3 | `default` (same file as X4) | builds, not tested here |

## What it does

**Reading**

- EPUB, TXT, Markdown and XTC/XTCH books, with tables, footnotes, pictures and
  text in Arabic, Hebrew and Indic scripts.
- Text settings with a live preview: font, size, spacing, margins, alignment,
  hyphenation, bionic reading. Fonts from the SD card, including TTF and OTF on
  the X4 Pro.
- Clippings across page breaks, page marks, and an export to
  `My Clippings.txt`.
- Offline StarDict dictionaries, with lookup history and suggestions for
  misspelled words.
- KOReader-compatible progress sync, Bluetooth page turners, OPDS catalogues.

**Wiki** (needs an `.xwa` archive on the card)

- Search with suggestions, a title list, contents, find in article,
  recent articles and a picture viewer.
- Search for a word, the title or the author from inside a book.

**Around the books**

- Library, recent books, favourites and a file browser.
- Reading statistics: goals, streaks, heatmap, profile, achievements, export and
  import.
- Flashcards from CSV files.
- Seven Home themes and a choice of sleep screens.
- File transfer over Wi-Fi (web page, WebDAV, Calibre) or USB (X4 Pro).

The [user guide](./USER_GUIDE.md) explains how to use all of it.

## Installing

> [!WARNING]
> Some X4 Pro units are locked against USB flashing
> ([CrossPoint issue 212](https://github.com/crosspoint-reader/crosspoint-reader/issues/212)).
> On those, a firmware that does not start may not be recoverable. Read
> [recovering a bricked Xteink](./docs/fix-bricked-xteink.md) first.

1. Build the firmware (below), or download it from a build under this
   repository's **Actions** tab.
2. Flash the `.bin` over USB at <https://crosspointreader.com/install>. Only the
   app is replaced; never flash a bootloader or partition table from here.

Do not use **Check for updates** on the device. It looks at CPR-vCodex's
releases, so on an X4 it would replace this firmware, and it has nothing for the
X4 Pro.

## Building

```bash
git clone --recursive https://github.com/EpicDomi/cpr-vcodex-wiki-x4pro
```

```bash
pio run -e x4pro
```

```bash
pio run -e default
```

The finished file is in `artifacts/`. [Getting started](./docs/contributing/getting-started.md)
covers the first-time setup, and [the simulator notes](./agent-docs/simulator.md)
explain how to run the firmware on a computer.

## Documentation

- [User guide](./USER_GUIDE.md)
- [SD card fonts](./docs/sd-card-fonts.md), [dictionaries](./docs/dictionary.md),
  [bionic reading](./docs/focus-reading.md)
- [File transfer and web page](./docs/webserver.md), [its
  endpoints](./docs/webserver-endpoints.md), [connection
  problems](./docs/troubleshooting.md)
- [For developers](./docs/contributing/README.md), [file
  formats](./docs/file-formats.md), [translations](./docs/i18n.md)

## Credits

- The **CrossPoint Reader** project and its contributors, for the base and the
  FreeInk hardware library.
- **franssjz** and the CPR-vCodex contributors.
- [zgredex](https://github.com/zgredex) for the Lyra Carousel theme, and
  [erickosanchezj](https://github.com/erickosanchezj) for adapting it.
- [Julia Nguyen](https://github.com/uxjulia) and
  [CrossInk](https://github.com/uxjulia/CrossInk) for the first highlighting
  feature in CPR-vCodex.
- The [translators](./docs/translators.md).

Licences are in [LICENSE](./LICENSE) and [licenses/](./licenses).
