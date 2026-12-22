# User guide

How to use this firmware on the Xteink X4 Pro and X4. What applies to one device
only is marked.

- [1. Buttons and touch](#1-buttons-and-touch)
- [2. Turning on and off](#2-turning-on-and-off)
- [3. Home and Apps](#3-home-and-apps)
- [4. Reading](#4-reading)
- [5. Wiki](#5-wiki)
- [6. Getting files onto the reader](#6-getting-files-onto-the-reader)
- [7. Settings](#7-settings)
- [8. Sleep screen](#8-sleep-screen)
- [9. Fonts](#9-fonts)
- [10. KOReader sync](#10-koreader-sync)
- [11. Problems and recovery](#11-problems-and-recovery)

## 1. Buttons and touch

### X4 Pro

The X4 Pro has a touchscreen, a **Home** key below it, two side buttons and
**Power**.

| Gesture | What it does |
|---|---|
| Tap a row | Open or change it |
| Swipe up or down | Scroll a list |
| Long-press a row | Extra options, such as delete |
| Swipe in from the left edge | Back (the edge can be changed) |
| Swipe down from the top edge | Frontlight panel; while reading, the reader menu |
| Swipe up from the bottom edge | Home |
| **Home** key: tap / double tap / hold | Home / light on or off / reader menu (can be changed) |
| **Power**: short / double click / hold | Nothing / light on or off / sleep (can be changed) |

The **frontlight panel** sets brightness and warmth. While reading you can also
slide a finger along the left edge of the screen for brightness and the right
edge for warmth.

### X4

| Where | Buttons |
|---|---|
| Bottom edge | **Back**, **Confirm**, **Left**, **Right** |
| Right side | **Power**, **Up**, **Down**, **Reset** |

Every on-screen hint above the bottom buttons says what they do on that screen.
They can be swapped in **Settings > Controls**.

### Screenshots

Press **Power** and the lower side button together, or choose **Take
screenshot** in the reader menu. Pictures go to the `screenshots` folder.

## 2. Turning on and off

Hold **Power** for about half a second to sleep or wake. The reader also sleeps
by itself after ten minutes without use (**Settings > Display > Time to
Sleep**). If it is frozen, press **Reset**, then hold **Power**.

## 3. Home and Apps

Home shows your current book, recent books or favourites, and shortcuts. **Apps**
holds the rest. **Settings > Apps > Shortcuts** decides which shortcuts are
shown, where, and in what order. **Settings > Display > UI Theme** changes the
layout of Home.

| Shortcut | What it is |
|---|---|
| Browse Files | The folders on the card. Hold on a file for delete, rename and move. |
| Library | All books by title, author or recent, with search |
| Recent Books, Favorites | Lists of books |
| Wikipedia | The offline wiki |
| Dictionary | Look up a typed word |
| Highlights | Clippings and page marks from every book |
| Reading Stats, Heatmap, Profile | Your reading, by book and by day |
| Achievements | Goals reached |
| Flashcards | Study a CSV file of cards |
| File Transfer, OPDS Browser | Get books onto the card |
| Sync Day | Set the date, which the statistics need |
| Sleep | Choose and preview sleep pictures |
| Screen Clean | Clears ghosting from the screen |
| If found | Shows the text in `if_found.txt`, for whoever finds the reader |

**Flashcards:** each line of the CSV file is one card, front then back. Study
only the cards that are due, a shuffled set, endless practice, or the file in
order.

**Statistics and the date:** the X4 has no clock that runs while it sleeps. Use
**Sync Day** once before reading each day, or reading is counted on the wrong
day. The X4 Pro has a clock chip and needs it only now and then.

## 4. Reading

| | X4 Pro | X4 |
|---|---|---|
| Next, previous page | Swipe left, right; side buttons | **Right**, **Left**; side buttons |
| Next, previous chapter | Hold a side button | Hold the same buttons |
| Reader menu | Tap the middle, or swipe down from the top | **Confirm** |
| Leave the book | **Home** key | **Back** |
| Page mark | Reader menu | Hold **Confirm** |

All of these can be changed in **Settings > Controls**.

### Reader menu

The menu opens the text settings, chapters, footnotes, dictionary, wiki search,
clippings, page marks, night mode, light, orientation, automatic page turning, a
jump to a percentage, a QR code of the page's text, and sync. **Mark as finished**
closes the book's statistics. **Delete Book Cache** lays the book out again if a
page looks wrong.

**Text Settings** shows a preview while you change the font, size, spacing,
margins, alignment and bionic reading.

### Clippings and page marks

- **X4 Pro:** hold a finger on a word, then tap the last word or drag to it. You
  can turn the page first and tap a word there.
- **X4:** choose **Create Clipping** in the menu, move with the buttons, and press
  **Confirm** on the first and the last word.

Then choose **Clip**, **Look Up**, or **Wiki**. Clippings are marked on the page,
listed under **View Clippings**, and added to `My Clippings.txt` on the card.

A **page mark** remembers a page rather than a piece of text.

### Dictionary

Put a StarDict dictionary in its own folder under `/dictionaries` and choose it
under **Dictionary** in the reader menu. Looked-up words are listed under
**Lookup history**. See [dictionaries](./docs/dictionary.md).

### Good to know

- The built-in fonts cover Latin (with Vietnamese) and Cyrillic. For other
  scripts, [install a font](#9-fonts).
- The first time a large chapter or cover is opened, it takes a moment. After
  that it comes from the card.
- GIF pictures show their first frame. A picture that cannot be read becomes a
  placeholder.

## 5. Wiki

Make an archive on a computer with
[xwa-tool](https://github.com/EpicDomi/xwa-tool) and copy the `.xwa` file into
the `wiki` folder on the card. The X4 needs an archive made for it (**compact**);
the X4 Pro reads both kinds.

The wiki's front page has search, the article you were reading, recent articles,
**On this day**, a random article and the main page. If there are several
archives, **Change archive** switches between them.

In an article:

- turn pages as in a book, and tap links to follow them. **Back** returns to the
  article before;
- the menu has the contents, the links and tables on the page, **Find in
  article**, and text settings;
- tap a picture or a table to see it full screen, zoom it and move around it.

From a book, choose **Wiki** for a selected word, or **Search Wikipedia** in the
reader menu to look for a word, the title or the author.

## 6. Getting files onto the reader

Open **File Transfer**:

- **Join a Network**, then open the address shown (or scan the code) in a browser
  on the same network. You can upload, download, rename and delete files, change
  settings, and manage fonts.
- **Create Hotspot**, to connect a phone or computer directly.
- **Calibre Wireless**, to receive books from Calibre with the
  [CrossPoint plugin](https://github.com/crosspoint-reader/calibre-plugins/releases).
  In the plugin's settings, set **Host** to the address on the reader's screen.
- **USB Drive** (X4 Pro), to see the card as a drive on a computer. Eject it
  there before unplugging, and do not switch the reader off meanwhile.

There is no password, so anyone on the same network can reach the files while
this screen is open. More in [the web page guide](./docs/webserver.md).

**OPDS Browser** downloads books from an online catalogue or a Calibre content
server. Add up to eight in **Settings > Network > OPDS Servers**. A Calibre
address usually ends in `/opds`, and its login must be set to Basic.

## 7. Settings

| Tab | What is in it |
|---|---|
| Display | Sleep screen, time to sleep, battery percentage, full refresh interval, theme, menu font, dark mode, light on wake (X4 Pro) |
| Reader | Text settings, fonts, library, orientation, text darkness, pictures, menu style, status bar, reading cache |
| Controls | Buttons, touch and gestures (X4 Pro), power button, what holding a button does |
| Network | Wi-Fi, Bluetooth page turner, KOReader sync, OPDS servers |
| Apps | Sync Day, reading stats, achievements, flashcards, wiki, shortcuts |
| System | Language, keyboards, clock, updates, timing log, about |

A few that need a word of explanation:

- **Refresh Frequency:** e-ink keeps a faint ghost of earlier pages. This is how
  many pages are turned before a full, flashing refresh clears it.
- **Text Darkness:** **Crisp** turns the grey edges of letters off.
- **Side Button Actions** (X4 Pro): what a tap, double tap and hold of each side
  button do in a book.
- **Move completed books:** finished books go to the `finished_books` folder. Your
  place, clippings and statistics go with them.
- **Export Reading Stats** writes a copy to the `exports` folder. A dated backup is
  also made there every seven days; **Import** reads either.
- **Timing Log:** records how long things take, for finding slow spots. Leave it
  off otherwise.
- **Check for updates:** do not use it with this firmware. It looks at
  CPR-vCodex's releases and would replace this firmware on an X4.
- **SD Card Firmware Update:** installs a `.bin` file from the card.

## 8. Sleep screen

| Mode | Behavior |
|------|----------|
| **Dark** (default) | The logo on a dark background. |
| **Light** | The logo on a white background. |
| **Custom** | A custom image from the SD card (see below). Falls back to **Dark** if no custom image is found. |
| **Cover** | The cover of the currently open book. Falls back to **Dark** if no book is open. |
| **Cover + Custom** | The cover of the currently open book, shown only while actively reading. Falls back to **Custom** behavior when not reading. |
| **Reading Dashboard** | A reading summary with daily goal, streak, totals, achievements, and recent-book progress. |
| **Cover + Stats v1** | The current book cover with compact book/global reading stats. Falls back to **Reading Dashboard** if no cover can be rendered. |
| **Cover + Stats v2** | The current book cover with a compact global stats footer. Falls back to **Reading Dashboard** if no cover can be rendered. |
| **Custom + Stats v1** | A custom sleep image with the same compact book/global stats overlay as **Cover + Stats v1**. Falls back to **Reading Dashboard** if no custom image is found. |
| **Custom + Stats v2** | A custom sleep image with the same compact stats footer as **Cover + Stats v2**. Falls back to **Reading Dashboard** if no custom image is found. |
| **Quick Resume** | The page you were on, with a small mark, for the fastest return. |
| **Transparent** | A custom picture with transparent parts, drawn over the page you were on. |
| **None** | A blank screen. |

**Cover Mode** fits the cover inside the screen or fills it. **Cover Filter** shows
it in greys, in black and white, or inverted.

**Your own pictures:** put `.bmp` or `.png` files in a folder named `.sleep` or
`sleep` on the card, or choose another folder in the **Sleep** app, which also
previews them and sets the order. A single `sleep.bmp` or `sleep.png` beside the
other folders is used when no such folder has pictures. 480x800 pixels fits both
devices (528x792 on an X3).

## 9. Fonts

Bookerly is built in, and Noto Sans on the X4 Pro. To add others:

- **Settings > Reader > Manage Fonts** downloads them over Wi-Fi;
- the **Fonts** page in File Transfer uploads them;
- or copy them to `/fonts` on the card, one folder per family.

The X4 needs fonts in the `.cpfont` format. The X4 Pro also reads `.ttf` and
`.otf` files. See [SD card fonts](./docs/sd-card-fonts.md).

## 10. KOReader sync

The reader can sync reading progress with KOReader-compatible sync servers.
It also interoperates with KOReader apps/devices when they use the same server and credentials.

Each account is stored as a named profile. A profile contains its own username, password, server, document matching method, metadata preference, and sync behavior. Up to eight profiles can be saved, and changing or registering one profile does not silently replace the active profile.

Profile options:

* **Send Metadata:** Include the EPUB filename, title, and authors in progress uploads. This is off by default.
* **Sync Behavior — Ask Every Time:** Show the remote/local choice during a manual sync.
* **Sync Behavior — Smart Sync:** Check both supported document hashes, upload when local progress is farther ahead, apply remote progress when it is farther ahead, and do nothing when both sides match.
* **Sign Up:** Create the account using this profile's username, password, and server. It neither activates the profile nor changes an already configured server.

### Option A: Public KOReader Server (`sync.koreader.rocks`, default)

When a profile's **Sync Server URL** is left empty, the reader uses `https://sync.koreader.rocks:443`. Both the KOReader Sync settings and the profile editor show the resolved address beside **Default**. Page starts are recorded as chapter-content offsets and sent with the corresponding standard KOReader XPath, so devices with different fonts or layouts can return to the same text.

1. On each reader:

   - Go to **Settings > Network > KOReader Sync**.

   - Add or edit a named profile with the same **Username** and **Password** (enter the plain password; the reader computes MD5 internally).

   - Leave **Sync Server URL** empty (or set it to `https://sync.koreader.rocks:443`).

   - Choose the metadata and sync behavior preferences, save, and **Set as Active**. For an existing account, run **Authenticate**. To create a new account, run **Sign Up** once on the first device; on every other device, run **Authenticate**.

2. The equivalent command-line registration method is:

```bash
USERNAME="user"
PASSWORD="pass"
PASSWORD_MD5="$(printf '%s' "$PASSWORD" | openssl md5 | awk '{print $2}')"

curl -i "https://sync.koreader.rocks:443/users/create" \
  -H "Accept: application/vnd.koreader.v1+json" \
  -H "Content-Type: application/json" \
  --data "{\"username\":\"$USERNAME\",\"password\":\"$PASSWORD_MD5\"}"
```

When this returns `HTTP 402` with `{"code":2002,"message":"Username is already registered."}`, pick a different username or authenticate with that existing account.

### Option B: CrossPoint Sync Server (`sync.crosspointreader.com`)

To use the CrossPoint server, explicitly set the profile's **Sync Server URL** to `https://sync.crosspointreader.com`. Configure the same address and credentials on every device, save, and **Set as Active**. Run **Sign Up** once for a new account, or **Authenticate** for an existing one.

Accounts are specific to each server. KOReader public-server credentials do not automatically create an account on the CrossPoint server, and vice versa. Existing profiles with an explicit server URL continue to use that address; leaving the URL empty selects the public KOReader server above.

### Option C: Self-Hosted Server (Docker Compose)

1. Start a sync server:

```bash
mkdir -p kosync-quickstart
cd kosync-quickstart

cat > compose.yaml <<'YAML'
services:
  kosync:
    image: koreader/kosync:latest
    ports:
      - "7200:7200"
      - "17200:17200"
    volumes:
      - ./data/redis:/var/lib/redis
    environment:
      - ENABLE_USER_REGISTRATION=true
    restart: unless-stopped
YAML

# Docker
docker compose up -d

# Podman (alternative)
podman compose up -d
```

> [!NOTE]
> `ENABLE_USER_REGISTRATION=true` is convenient for first setup. After creating your users, set it to `false` (or remove it) to avoid unexpected registrations.

2. Verify the server:

```bash
curl -H "Accept: application/vnd.koreader.v1+json" "http://<server-ip>:17200/healthcheck"
# Expected: {"state":"OK"}
```

3. Register a user once with the profile's **Sign Up** action. The equivalent command-line method is shown below.
   The reader authenticates against KOReader Sync (`koreader/kosync`) using an MD5 key, so register using the MD5 of your password:

> [!WARNING]
> Sending a reusable MD5-derived password over plain HTTP is insecure.
> Create unique sync-only credentials and do not reuse main account passwords.
> Prefer `https://<server-ip>:7200` whenever traffic leaves a fully trusted LAN or when using untrusted networks.
> Use `curl -k` only for self-signed certificate testing.

```bash
USERNAME="user"
PASSWORD="pass"
PASSWORD_MD5="$(printf '%s' "$PASSWORD" | openssl md5 | awk '{print $2}')"

curl -i "http://<server-ip>:17200/users/create" \
  -H "Accept: application/vnd.koreader.v1+json" \
  -H "Content-Type: application/json" \
  --data "{\"username\":\"$USERNAME\",\"password\":\"$PASSWORD_MD5\"}"
```

If this returns `HTTP 402` with `{"code":2002,"message":"Username is already registered."}`, the account already exists.

4. On each reader:
   
   - Go to **Settings > Network > KOReader Sync**.
   
   - Add or edit a named profile with the same **Username** and **Password** (enter the plain password; the reader computes MD5 internally).
   
   - Set that profile's **Sync Server URL** to `http://<server-ip>:17200`.
   
   - Choose the metadata and sync behavior preferences, then save, **Set as Active**, and run **Authenticate**.

If you use the HTTPS listener, use `https://<server-ip>:7200` (`curl -k` only for self-signed certificate testing).

### Syncing While Reading

Once any of the options above is set up, press **Confirm** while reading to open the reader menu, then select **Sync Progress**. Alternatively, set **Menu long press** in **Settings > Controls** to **KOSync** and hold Confirm to launch sync directly.

- With **Sync Behavior** set to **Ask every time**, choose **Apply Remote** to jump to remote progress or **Upload Local** to push current progress.
- With **Sync Behavior** set to **Smart sync**, the reader settles simple cases: upload when no remote progress exists, confirm and leave both unchanged when local and remote progress are already synchronized, upload when local progress is further ahead, or apply remote when remote progress is further ahead.

If low memory prevents a secure connection from starting on X3/X4, Sign Up, Authenticate, or a manual sync can restart the device and resume once with the same saved profile and book. If the retry fails, the error screen shows the configured server and the available ESP, TLS, and HTTP diagnostics. A sign-up request that may already have reached the server is not automatically replayed by this recovery; authenticate first to check whether the account was created.

## 11. Problems and recovery

**A book looks wrong or opens slowly every time:** **Delete Book Cache** in the
reader menu.

**A crash:** the reader writes `crash_report.txt` to the card. More detail is in
`/.crosspoint/cpr-vcodex-logs`. For live messages over USB, run
`python3 scripts/debugging_monitor.py` on a computer (needs `pyserial`,
`colorama` and `matplotlib`).

**It keeps restarting:** after a few failed starts it skips the last book by
itself. On the X4 you can also press **Reset**, then hold **Back** and **Power**, to
start at Home. If that does not help, the files in the
hidden `.crosspoint` folder on the card may be damaged. Deleting `epub_…` folders
there loses only the prepared pages and the place in those books. Deleting the
whole folder also loses settings, statistics, clippings and page marks, so copy it
to a computer first.

### SD firmware recovery (including USB-locked X3)

The e-ink screen keeps its last image without power, so an unchanged screen does not necessarily mean the device is bricked. To enter the firmware picker without navigating the normal UI:

1. Put one known-good `.bin` firmware file for your device in the SD card root (X4 Pro files have `x4pro` in their name). For deterministic blind recovery, use a clean FAT32/exFAT card with no directories or other BIN files.
2. Start with the device fully asleep. On an X3, hold the upper side/page button (`UP`). On an X4 or X4 Pro, hold the lower side/page button (`DOWN`); their upper button is wired to the ESP32 boot-strap pin and must not be used for recovery. Then press and hold Power as well.
3. Hold both buttons for 5–7 seconds. Release the side button first, keep holding Power for about one more second, then release it.
4. Wait at least 30 seconds for the SD card and recovery picker to initialize.
5. Select the BIN. On the X4 Pro, tap its row on the touchscreen. On button-only devices, press the logical `Confirm` button once; with the default front-button mapping, this is the second bottom-edge button.
6. Wait up to two minutes while the firmware is validated.
7. Accept the final confirmation. On the X4 Pro, tap the confirmation action on the right of the dialog. On button-only devices, press the logical `Right` button once; with the default mapping, this is the fourth bottom-edge button. The final dialog deliberately uses `Left` for cancel and `Right` for confirm; pressing `Confirm` again does not start flashing.
8. Do not press buttons, remove the SD card, or interrupt power for at least three minutes. The device restarts automatically after a successful flash.

When the display is not working, connect a serial monitor if possible and look for `Recovery firmware mode`, `Selected`, `image validation`, and `SD firmware update complete` messages before repeating any step.
