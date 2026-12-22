# Branding inventory

Every place that carries another project's name, logo, address or trademark, as
of the December 2026 audit. It is the checklist for giving this firmware its
own name. Nothing here has been renamed yet.

How to read the groups:

- **A: people see it.** Change all of it for a release under a new name.
- **B: addresses and accounts.** Replace with your own, or remove the feature.
- **C: identifiers.** Hidden names that saved files or other programs depend on.
  Keep, or change only with a migration. The reason is given for each.
- **D: internal code names.** No effect on the device. Renaming is optional and
  makes later CrossPoint merges harder.
- **E: project files.** Documentation, repository and build files.
- **F: credit and licences.** Must stay.

To check for stragglers after a rename:

```bash
git grep -niE 'crosspoint|vcodex|cpr[-_ ]|crossink|franssjz|boydj|wikipedia'
```

## A. What people see

### On the device

| What | Now | Where |
| --- | --- | --- |
| Logo on the boot screen and default sleep screen | "VCODEX" wordmark | `src/images/Logo.h` (made from `Logo.png`, `logo.svg`), drawn in `BootActivity.cpp`, `SleepActivity.cpp` |
| Name under that logo, and on the reading-dashboard sleep screen | CPR-vCodex | `STR_CPR_VCODEX`, in 23 translation files |
| Version text: boot screen, Settings header, About, Check for updates | ends in `-cpr-vcodex` or names the build | `scripts/git_branch.py`, fallback in `platformio.ini` (`CROSSPOINT_VERSION`) |
| Home theme | Lyra vCodex ("Lyra Custom" in most other languages) | `STR_THEME_LYRA_CUSTOM` |
| Sync feature, its settings page, sign-in fields and messages, button and power-key actions | CrossPoint Sync, CrossPoint Username, CrossPoint Password, "CrossPoint sync is ready to use" | `STR_KOREADER_SYNC`, `STR_KOREADER_AUTH`, `STR_KOREADER_USERNAME`, `STR_KOREADER_PASSWORD`, `STR_KOSYNC`, `STR_SYNC_READY`, in all 35 files |
| Sync server type | CrossPoint | `STR_CROSSPOINT`. This names the other project's server, so it can stay |
| Calibre instructions | "Install CrossPoint Reader plugin" | `STR_CALIBRE_INSTRUCTION_1`. This names a real plugin, so it can stay |
| Font download sources | CrossPoint, CPR-vCodex | `FontDownloadActivity.cpp`. These name where fonts come from |
| Hotspot name | CrossPoint-Reader | `AP_SSID`, `CrossPointWebServerActivity.cpp` |
| Web address of the reader | `crosspoint.local` | `AP_HOSTNAME` in `CrossPointWebServerActivity.cpp`, `HOSTNAME` in `CalibreConnectActivity.cpp` |
| Name shown by your router | CrossPoint-Reader-(number) | `WifiSelectionActivity.cpp` |
| USB drive and serial name (X4 Pro) | CPR_vCodex_X4_Pro by CPR-vCodex | `USB_PRODUCT`, `USB_MANUFACTURER` in `platformio.ini` |
| Device name in the sync server's records and other readers | CrossPoint | `DEVICE_NAME`, `KOReaderSyncClient.cpp` |
| Wiki app, its description, reader menu entry | Wikipedia, Search Wikipedia | `STR_WIKIPEDIA`, `STR_WIKIPEDIA_DESC`, `STR_SEARCH_WIKIPEDIA` |
| Wiki icons | Wikipedia's W | `icon_wikipedia_24`, `icon_wikipedia_32` in `customListIcons.h`; `WikipediaIcon` in `icons/wikipedia.h` |

"Wikipedia" and its W are trademarks of the Wikimedia Foundation. The app also
opens any other wiki, so "Wiki" with a plain icon is both safer and more exact.

KOReader, Calibre and Xteink are named only to describe compatibility. That use
is normal and can stay.

### In the browser (file transfer pages)

| What | Now | Where |
| --- | --- | --- |
| Page titles | CPR-vCodex, Files / Fonts / Settings / if_found.txt - CPR-vCodex | `HomePage.html`, `FilesPage.html`, `FontsPage.html`, `SettingsPage.html`, `IfFoundPage.html` |
| Large heading | CPR-vCodex | `IfFoundPage.html` |
| Brand at the top and bottom of each page | CPR-vCodex | `shared/Header.html.inc`, `shared/Footer.html.inc` |
| Logo and browser tab icon | CrossPoint's book mark | `assets/crosspoint-icon.svg` |
| Colours | CrossPoint's brand colours | `assets/web.css` |
| Links in the footer | crosspointreader.com and CrossPoint's GitHub | `shared/Footer.html.inc` |
| Credit line | "Built on CrossPoint Reader and CrossPoint vCodex" | `shared/Footer.html.inc`. Keep as credit |
| First line of the picture-conversion log | CPR-vCodex and version | `FilesPage.html` |

### In files people may open

| What | Now | Where |
| --- | --- | --- |
| Hidden data folder on the card | `.crosspoint` | see C |
| Diagnostic folder | `.crosspoint/cpr-vcodex-logs` | `CprVcodexLogs.h`, `CprVcodexLogs.cpp`, `BootRecovery.cpp` |
| First line of a crash report | "CrossPoint version:" | `lib/hal/HalSystem.cpp` |
| Messages over USB | "Starting CrossPoint version", "Using Lyra vCodex theme", "compatible crosspoint-sync server", "carried over from vCodex settings" | `main.cpp`, `UITheme.cpp`, `ClippingSync.cpp`, `JsonSettingsIO.cpp` |
| Name inside the firmware file | `cpr-vcodex` | `project_name` in `src/version.cpp` |
| Firmware file names | `<version>-cpr-vcodex.bin`, `-x4pro-cpr-vcodex.bin` | `scripts/package_vcodex_bin.py` |

## B. Addresses and accounts

| What | Now | Where |
| --- | --- | --- |
| Update check | franssjz's website, repository file and releases | `src/network/OtaUpdater.cpp` |
| Font downloads | `crosspoint-reader/crosspoint-fonts`, `franssjz/cpr-vcodex` | `FontDownloadActivity.h` |
| Optional sync server | `https://sync.crosspointreader.com` | `KOReaderCredentialStore.cpp` |
| Default sync server | `sync.koreader.rocks` (KOReader's own) | `KOReaderCredentialStore.cpp` |
| How the reader introduces itself to websites and book catalogues | `CrossPoint-ESP32-<version>` | `src/network/HttpDownloader.cpp` |
| Library-loan licence server name | `lcp.freeink.org` | the FreeInk library |
| Installer page | `crosspointreader.com/install` | `README.md` |
| Donation links | franssjz, Ko-fi, royalty.dev/crosspoint-reader | `.github/FUNDING.yml`, `docs/index.html` |
| Issue form links | crosspoint-reader's discussions, scope and roadmap | `.github/ISSUE_TEMPLATE/` |
| Simulator source | `boydj/crosspoint-simulator`, branch `cpr-vcodex` | `platformio.ini` |
| Hardware library | `Free-Ink/freeink-sdk` | `.gitmodules` |

## C. Identifiers other things depend on

| What | Why it matters | Advice |
| --- | --- | --- |
| Folder `/.crosspoint` and everything in it (settings, statistics, progress, clippings, caches; written out in about 45 source files) | All saved data lives here, and other CrossPoint firmware uses the same folder | Keep. If changed: one constant first, then move the folder once at start-up |
| Sync device id `crosspoint-reader` (`KOReaderSyncClient.h`, tested by `SyncExtensionsTest`) | Servers recognise the reader's own uploads by it | Keep, or accept one-time confusion about which device wrote a position |
| Sync type `CROSSPOINT` in saved profiles; web setting names starting `ko` | Saved settings | Keep |
| Discovery answer `crosspoint (on <name>);<port>` (`CrossPointWebServer.cpp`) | The Calibre plugin looks for this word | Keep |
| WebDAV lock owner `crosspoint` (`WebDAVHandler.cpp`) | Nothing reads it | Free to change |
| Board tag `CROSSPOINT-BOARD-V1:<board>;` (`FirmwareBoardTag.cpp`) | Stops firmware for the wrong device being installed, also by CrossPoint's own installer | Keep |
| Font format `CPFONT`, `.cpfont` files, `fonts.json` | Published fonts use it | Keep |
| `x-locations`, `crossink-locations` (`StablePageNumbers.cpp`) | Markers inside books made by other tools | Keep |
| Key text "CrossPoint" for the oldest Wi-Fi file (`WifiCredentialStore.cpp`) | Needed to read files from very old versions | Keep, or drop that old import |
| Release names ending `-cpr-vcodex` (`ReleaseJsonParser`, `git_branch.py`, `pre_release_check.py`, `sync_autoflash_firmware.py`, `release_notes_from_changelog.py`, `release.yml`) | The updater and scripts look for this ending | Change all together, with the update address |
| Browser storage key `crosspoint.files.uploadSettings.v1` (`FilesPage.html`) | Remembers upload choices per browser | Free to change; choices reset once |
| Activity name `CrossPointWebServer` (`ActivityManager.cpp`, `CrossPointWebServerActivity.h`) | Compared inside the firmware only | Change both together |
| `/assets/crosspoint-icon.svg` | Address used by the pages | Change with the logo |

## D. Internal code names

- Files and classes: `CrossPointSettings`, `CrossPointState`,
  `CrossPointWebServer`, `CrossPointWebServerActivity`, `CrossPointPosition`,
  `CprVcodexLogs`; in total about 1,600 mentions.
- Names inside them: `CrossPointOrientation`, `CrossPointTiltPageTurn`,
  `CrossPointHttpServer`, `usesCrossPointSyncServer`, `toCrossPoint`,
  `KOReaderServerType::CROSSPOINT`, `CROSSPOINT_SYNC_SERVER_URL`,
  `FONT_RELEASE_REPO_CROSSPOINT`, `FONT_RELEASE_REPO_VCODEX`, `LYRA_CUSTOM`,
  `UIIcon::Wikipedia`, `SEARCH_WIKIPEDIA*`, `crosspointVersion` (web page).
- Build switches: `CROSSPOINT_VERSION`, `CROSSPOINT_BOARD_NAME`,
  `CROSSPOINT_ACCELERATED_IMAGES`, `CROSSPOINT_VECTOR_FONTS`,
  `CROSSPOINT_FLASH_BLOBS`, `CROSSPOINT_PACKED_BUILTIN_FONTS`,
  `CROSSPOINT_SERIAL_TEST_HOOKS`, `CROSSPOINT_WAIT_FOR_USB_SERIAL`,
  `CROSSPOINT_TOUCH_EDGE_LATCH`, `CROSSPOINT_EMULATED`, `CROSSPOINT_RC_HASH`,
  `CROSSPOINT_PARSER_TEST`, `CPR_BUILTIN_SANS`,
  `CPR_ENABLE_GERMAN_HYPHENATION`, `CPR_DISABLE_EVENT_LOGS`,
  `CPR_CROSSPOINT_VERSION`, `CPR_BUILD_VERSION_STRING`, `CPR_STRINGIFY`,
  `CPR_VCODEX_*`, `VCODEX_*`, and the `[crosspoint]` section of
  `platformio.ini`.
- Library name prefixes `crosspoint_tinfl_*`, `crosspoint_mz_*`
  (`MinizConfig.h`) keep two copies of a library apart.
- Simulator switches `CROSSPOINT_SIM_*` and
  `CROSSPOINT_SIMULATOR_PROJECT_WEBSERVER` belong to the simulator's own
  repository; `CPR_NAV_SCREEN`, `CPR_KOREADER_*`, `CPR_POPUP_*`,
  `CPR_OPDS_FEED_URL` belong to test scripts.
- Tests: `crosspoint_test_common`, `crosspoint_reader_tests`,
  `crosspoint_body_font_test`, temporary folder names beginning `cpr-`,
  `crosspoint-table-edge-cases.epub`, `cpr-hal-097f44e.patch`,
  `crosspoint-simulator-84c3421-vcodex.patch`, `test/README`.
- Patch markers "CrossPoint patch:", "CPR-vCodex patch:" and "CrossPoint wolfSSL
  compatibility overrides" in `scripts/patch_*.py` and `scripts/*_patches/`. The
  scripts look for these exact words to know a library is already patched.
- Hash seed `CrossPoint/OtSyllableMachines/v1` (`gen_ot_shaper_machines.py`).
- Comments that mention CrossPoint, vCodex, CrossInk or a "fork" to explain
  where code came from. They help with merges.

## E. Project files

- **This repository's name** and its `xwa-tool` companion's references to it.
- **Main documents:** `README.md`, `USER_GUIDE.md`, `AGENTS.md`, `CLAUDE.md`.
- **Inherited project papers:** `CHANGELOG.md` (CPR-vCodex's history),
  `SCOPE.md`, `ROADMAP.md`, `GOVERNANCE.md` (CrossPoint's), and
  `.github/FUNDING.yml`, `.github/ISSUE_TEMPLATE/*`.
- **Guides in `docs/`:** `comparison.md`, `dictionary.md`, `file-formats.md`,
  `fix-bricked-xteink.md`, `hyphenation-trie-format.md`, `sd-card-fonts.md`,
  `troubleshooting.md`, `webserver.md`, `webserver-endpoints.md` and
  `contributing/*`.
- **CPR-vCodex's website in `docs/`:** `index.html`, `flash.html`,
  `tools.html`, `reading-stats-editor/index.html` (name in 22 languages),
  `assets/site.js` (over 200 mentions), `firmware/manifest.json`,
  `firmware/firmware.bin`.
- **Pictures in `docs/images/`:** `500x100.png` and `screenshots.png` (vCodex
  logo), `logotext_by_Which-Estimate4566.svg`, `cover.jpg`, `comparison/`,
  `focus-reading/`, `wifi/` (screenshots showing old names), and
  `spiflash/crosspoint_spiflash_backup.tar.xz`.
- **Automatic builds:** `release.yml`, `release-fonts.yml`,
  `release_candidate.yml` ("CrossPoint Release Candidate",
  `CrossPoint-RC-…`), `pre_release_check.yml`
  (`CPR-vCodex-…-firmware-budget`), `sync_autoflash_firmware.yml`,
  `pr-firmware-links.yml` and `ci.yml`.
- **Scripts:** `bin/build-vcodex.ps1`, `package_vcodex_bin.py`,
  `git_branch.py`, `pre_release_check.py`, `firmware_budget_report.py`,
  `sync_autoflash_firmware.py`, `release_notes_from_changelog.py`,
  `build_release_license.py`, `inspect_epub.py`, `repair_epub_xhtml.py`,
  `check_covers.py`, `generate_*` (author names in test books),
  `scripts/README.md`.
- **Development environment:** `nix/flake.nix` (`crosspoint-reader-shell`).
- **Agent notes:** `agent-docs/*`, `.agents/README.md`, `.agents/rules/*`, and
  the skills named `cpr-firmware`, `cpr-reading-stats`, `cpr-release`,
  `cpr-upstream-sync`.
- **FreeInk library** (`freeink-sdk`): mentions CrossPoint in comments and
  documents. It is another project and needs no change.

## F. Credit and licences: keep

- `LICENSE`: the copyright lines of the CrossPoint Reader organization and
  Owen H. The MIT licence requires both. Add your own line; do not replace them.
- `licenses/`: notices for fonts, libraries and copied code. The wording
  "CrossPoint changes…" describes who made a change and stays true.
- The finished firmware is under GPLv3 because it contains wolfSSL. A release
  must offer the matching source, so the source address in the licence file has
  to be this repository's (`build_release_license.py`, `licenses/README.md`).
- The credits in `README.md` and the web page footer.
