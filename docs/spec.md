# LexiPeek — spec

A pop-up dictionary and offline translator for the desktop, macOS first, then Windows and Linux. Select text in any app, press a hotkey: a card opens next to
the cursor with the dictionary entry and a translation made on this Mac. Close it and you are back where you were.
LexiPeek is the desktop sibling of [InkPeek](https://github.com/kafeg/inkpeek) (Android e-ink readers) and uses its
language packs.

## Goals
InkPeek's behaviour and data on the desktop, nearly 1:1: its card (dictionary, gloss, offline translation, ☆, notes),
its own dictionaries, its settings and its AI layer — in desktop form (menu bar, hotkey, an icon at the selection,
Service) instead of Android's intents, without what is e-ink only (black and white, no animations, the icon row).
- One card over any app, from a hotkey or an icon at the selection; it does not take focus.
- Dictionary first: the header with grammar from the packs, one short line per dictionary, the full entry and its
  sections, the base form of an inflected word; a phrase or a passage gets a word-by-word gloss, separable verbs
  included.
- Offline translation, three methods as in InkPeek: Fast · Mozilla, Direct · OPUS-MT, AI model · Hy-MT2 (Metal).
  The default is Direct · OPUS-MT (unlike InkPeek's Fast: a desktop has the memory, ~1.2 GB, and its quality is
  better); a pair's download brings it, removing a pair frees it; where no OPUS-MT model covers a pair or the machine
  cannot run it, the card uses Fast · Mozilla.
  Direct with a multi-target model: its tag (`>>deu<<`) before each sentence (InkPeek's) and before each piece of a
  sentence over 300 characters, cut after ", " / "; " / ": " (past ~128 tokens the model loses its way and Marian's own
  cut had no tag: the rest came out in another language); Marian splits no tagged piece again (a sentence starting in
  lower case after ". " lost its tag so); a ", " the model puts before a piece starting in lower case is dropped.
- Everything comes from the app's own downloads: InkPeek's `packs` release, checked by sha256 (M9's voice model: a
  pinned Hugging Face file, by sha256).

## Not yet
See Milestones. No browser extension: the hotkey and the icon at the selection work in browsers too.

## Principles
- The core works offline and without AI. AI is an optional, marked tab, asked only on the person's action.
- No guessing heuristics in data: forms, genders, lemmas come only from the packs.
- One heavy model in memory; it is unloaded when idle (the voice model of M9 may stay beside it).
- No telemetry, no accounts. Network: the pack list, downloads, the update check, AI when it is on.

## Platform
macOS 14+, Apple Silicon only. A menu-bar app (`LSUIElement`); while one of its windows is open (the LexiPeek window,
Settings, About, the first run) it is a regular app — in the Dock and ⌘Tab —, a menu-bar app again when all are
closed. Needs Accessibility (hotkey on the selection, reading the selected text); the first run asks for it and explains why.
While it is off (after a rebuild too: an ad-hoc signed build is a new app to it), every place says so: the menu-bar icon is ⚠ (its tooltip why), the menu's first item opens
System Settings → Accessibility, the Settings window and the LexiPeek window show a banner with "Open System
Settings…", and the lookup hotkey's card (to type in) has a line with the same link. Checked every second; all of it
goes the moment it is on. The same ⚠ (menu bar and tray, both OSes) when no language pack is installed ("Set Up a
Language Pack…" first in the menu, a banner in the windows, the card's "Open Settings → Packs") and when another app
has taken a hotkey ("Change the Hotkeys…"). Windows: a default hotkey taken by another app gives way to the key above
it (Win+Shift+D → E, Win+Shift+A → Q), saved as the setting; one still taken also gets a notification from the tray
icon (a click opens Settings → Hotkeys): the tray's ⚠ alone is easy to miss.
Windows 10 1809+ (x64): M8. Linux x64 (glibc 2.35+, X11 or Wayland with XWayland): M10.

## Stack
One C++ core with all the logic; a thin native shell per OS that only draws what the core gives it.

| part | what |
|---|---|
| `core/` | C++20, CMake, no UI and no OS headers. Libraries (vcpkg manifest, the same on every OS): sqlite3 (C API, own RAII wrapper), nlohmann/json, libcurl (own thin wrapper: Range, progress, cancel), hash-library (sha256), **libarchive** with zstd (packs' `.tar.zst` and `.zip`; StarDict's `.dict.dz` read by our own code on zlib), **utf8proc** (NFC, lowercase as InkPeek's `lowercase(Locale.ROOT)`, not case folding — strings are UTF-8 `std::string` everywhere), doctest. Sentences — our own UAX #29 segmenter, matching InkPeek's (ICU without abbreviation suppressions): InkPeek's `tests/sentences` and Unicode's `SentenceBreakTest.txt`. Regex — PCRE2 (never `std::regex`); formatting — `std::format`. Built and tested on its own (`lexipeek-cli`) |
| `core/include/lexipeek/` | the facade the shells call: plain structs, enums, `std::string`, `std::vector`, `std::optional`, errors as values — importable by Swift's C++ interop and used as is by C++ shells. No C API |
| engines | git submodules, the same pinned commits as InkPeek: Bergamot (RTranslator fork), PCRE2, fastText, llama.cpp (Metal on macOS) |
| `mac/` | Swift, SwiftUI + AppKit, as panerail: XcodeGen `project.yml`, `make build/test/install`. Calls the core through Swift's C++ interop. Menu bar (`LSUIElement`), non-activating `NSPanel` with a system material, hotkey (Carbon `RegisterEventHotKey`), selected text (AX only; the clipboard is never touched), Service, URL scheme, Accessibility, memory pressure |
| `win/` | (M8) Windows: WinUI 3 (Windows App SDK, C++/WinRT, unpackaged, self-contained) — the system's own controls, the core called directly; platform parts: `RegisterHotKey`, UI Automation, Credential Manager |
| `qt/` | (M6) Linux (and Windows until M8): Qt 6 Widgets in C++ — the core is called directly; the desktop's theme. Platform parts per OS (Linux: X11 / portals) |
| checks | warnings as errors, clang-tidy, ASan + UBSan test runs |
| CI | GitHub-hosted runners: **the core, the CLI and its tests on macOS, Windows and Linux from M0**; the mac app on macOS; a `v*` tag: the `.app` (ad-hoc signed; Developer ID and notarisation once there is an account), the Windows app (its folder zipped) and the Linux folder (`.tar.gz`, M10) on GitHub Releases |

Why native shells: the look must be the system's on every OS; on macOS almost everything is native anyway (panel,
material, Service, Accessibility), and SwiftUI settings look as in panerail. The rule (as panerail's `PaneRailKit`):
everything that decides lives in the core and is tested there; a shell has no logic of its own, so adding an OS is
drawing screens, not porting behaviour. Not used: Electron, Tauri, JVM, QML.

## Relation to InkPeek
Two projects, **no shared code**. **InkPeek is the reference** for behaviour and data formats; LexiPeek is written
to match it and is checked against it.
- **Formats** (`packs.json`, the sync log, the records schema) are defined in InkPeek's docs. A new or changed format
  is written there first, with test cases; then both apps implement it.
- **Cross-tests:** `tests/inkpeek` is a git submodule of InkPeek at a pinned commit, used only for its test data:
  golden words (`packs/tests/golden`), device cases (`app/src/androidTest/assets/cases.tsv`), sync cases. LexiPeek's
  tests run the same cases through `lexipeek-cli`. Moving the pin forward = catching up with the reference: bump,
  run the tests, fix LexiPeek.
- **Engines:** a test checks that LexiPeek's engine submodules are at the same commits as InkPeek's.
- What is ported from InkPeek (Kotlin → C++): `stardict/` (StarDict, Library, Short, Related, Separable), `packs/`
  (manifest, download, install), `mt/` (Engine, Llm, LangId, OfflineTranslation, method choice), the C++ of its
  `*_jni.cpp` without JNI; later `ai/` and `Store`.
- The two apps link to each other in their READMEs.

## Architecture
Laid out for every milestone now; a milestone fills a module, it does not reshape them.

```
mac/ (Swift)       menu bar · card · settings · onboarding · server (M7, 127.0.0.1 + token) · platform parts
win/ (C++/WinRT, M8) the same screens with Windows 11's own controls · platform parts
qt/  (C++, M6)     the same screens for Linux · platform parts per OS
core/ (C++, no UI)
  views    what each screen shows (card, packs list, settings state) — shells only draw it
  lookup   Request{text, source: hotkey | input | service | url | extension} → Card{kind, dictionary, translation, ai?}; the one entry for the card,
           the input field, the CLI and later the extension
  dict     Library, StarDict (.syn), header, gloss, separable verbs
  packs    manifest, resumable download, sha256, install, requirements → reasons
  mt       Translator (Bergamot: fast, direct; Llm: Hy-MT2), LangId, ModelHost, method choice
  store    sync log (append, HLC), merge, SQLite view; history, saved, ai answers
  ai       (M5) Provider: HTTP (Anthropic, OpenAI-compatible) and CLI (claude -p, codex exec); modules, prompts
  settings one JSON for the app and the CLI
  l10n     the UI's texts per language (the packs' answer languages): key → text, counts, numbers
cli/       lexipeek-cli: lookup, translate, langid, packs, bench, merge
```
- **Offline core, optional AI** (as in InkPeek): `lookup` never depends on `ai`. A card is complete without it; AI
  is a marked tab that asks only when opened, answers go to the store (`ai.put`) and come back offline.
- **Models in memory** (`ModelHost`): one heavy model at a time; idle unload after Languages → Translation's "Keep the model in memory" (5 min
  by default, for every method; InkPeek's 2 min for Hy-MT2 is not kept: one setting is simpler) and at once on the
  platform's memory-pressure signal. A request
  that needs an unloaded model shows the card at once (dictionary), the translation comes when the model is back.
  `lexipeek-cli bench` measures cold load, first and next translations, unload, reload and peak memory per method;
  numbers go to the spec, a test fails when reload gets slower than its budget.
- **M0 bench** (`lexipeek-cli bench`, de → ru, Release, median of 3 runs; Apple M2 Pro, 32 GB, macOS 15; model files
  in the file cache). "first" is one sentence, "next" a paragraph of three; MB loaded / working: the footprint after
  the load / after both translations; peak: the process's peak resident set.

  | method | load | first | next | unload | reload | first after reload | MB loaded | MB working | peak MB |
  |---|---|---|---|---|---|---|---|---|---|
  | fast (Mozilla de-en + en-ru) | 83 ms | 213 ms | 114 ms | 20 ms | 100 ms | 265 ms | 102 | 425 | 814 |
  | direct (OPUS-MT `deu_eng_fra_por_spa-sla`) | 134 ms | 1110 ms | 1520 ms | 40 ms | 134 ms | 905 ms | 252 | 1163 | 2074 |
  | llm (Hy-MT2 1.8B Q4, Metal) | 474 ms | 269 ms | 871 ms | 27 ms | 149 ms | 249 ms | 200 | 217 | 283 |

  - Reload from the file cache is ≤ 0.15 s for every method, so idle unload costs little: InkPeek's times are kept.
    The reload test's budgets (`tests/models_test.cpp`) are about 7× these numbers.
  - Hy-MT2's 1.1 GB of weights are mapped file pages that the GPU reads: they are not in the footprint or the
    resident set, but they take that memory as file cache. The very first run after a build took ~15 s (Metal
    compiles its shaders; macOS caches them).
  - OPUS-MT (no shortlist, a bigger model) is ~5–10× slower than Mozilla and needs ~1.2 GB while it translates;
    its peak (2 GB) is while loading. Mozilla's peak (0.8 GB) is loading both steps.
  - **Open question answered:** InkPeek's converted OPUS-MT int8 models load and translate correctly on Apple
    Silicon (marian with ruy, `gemm-precision: int8shiftAll`) and on x86-64 (intgemm; CI job `linux-x64` translates
    de → ru with `opus-deu_eng_fra_por_spa-sla` and runs the model tests).
- **Threads:** core calls are synchronous; the app runs them on one worker; a new request cancels the previous one.
  Direct runs one copy of its model, its pieces one after another (copies side by side were not word for word the same
  on Linux: removed).
- **Data:** `~/Library/Application Support/LexiPeek/` (packs, `settings.json`, `device.json`, `inkpeek-log/`,
  `sync-cache/`, SQLite); the sync folder is a setting (Settings → Sync). Windows: `%LOCALAPPDATA%\\LexiPeek` (not the roaming profile: packs are large), Linux: XDG dirs.
- **Platform parts** stay in the shells; the core never includes OS headers. Paths: `std::filesystem` with UTF-8
  (`u8path` care on Windows).
- **History from v1:** every card writes `history.seen`; the menu's Recents reads it (M2), Notes shows it (M3).

## Records and the sync log
The format (records schema, the sync log: a folder per device, `device.json`, monthly files, merge rules, compaction,
two installs with one id) is InkPeek's
[`docs/formats.md`](https://github.com/kafeg/inkpeek/blob/main/docs/formats.md), "Sync log" — one format, no versions;
its cases are `tests/sync/` there, run here through `tests/inkpeek`. No servers of ours: a folder another tool keeps the
same everywhere (Syncthing, a cloud drive, a NAS share).
- **Where the log is.** The whole own log stays in the data dir (`<data>/inkpeek-log/<id>/`): no sync folder, nothing
  else. With one, each own line goes there too at once; lines written while it is away (an unmounted share) go when it is
  back. Other devices' folders are copied into `<data>/sync-cache/`, so the records stay while the folder is away. The
  device is made at the first start (`<data>/device.json`, survives a reinstall), named as the computer.
- **Reading.** At launch, then whenever the folder's files change: the shells' timer asks the core every 30 s, which
  compares the files' names, sizes and times and reads nothing when nothing changed; a change shows in Notes.
- **Two installs with one id.** The check runs once per folder before the first write there, and again before every
  write there (two installs started before either wrote both pass the first): the folder's newest own lines must be
  lines of the local own log (the format's `last`, with the whole own log kept), else a new id; this install's lines the
  folder lacks go there as the new id's, with their times.
- **A new install** with its data folder deleted makes a new device; its earlier logs are read as any other device's.
- **Screens** (the owner's cut, 01.11): one Settings section, Sync, with tabs (Sync here; Anki joins it). The Sync tab:
  the folder (Choose… / Change…: the system's folder picker), a hint how to keep it the same everywhere (Syncthing,
  Nextcloud, Dropbox, iCloud Drive, OneDrive, a NAS; Syncthing works best), one status line (read at, written at, not
  reachable). No device list, names or "Continue as". Help: topic Sync, a few lines. All of it from the core's views.

## Card and screens
From the study of other translators (private research): the most common complaints are a pop-up that takes focus,
a window on the wrong screen, and a clipboard overwritten by Cmd+C.
- **Look:** system on every OS — fonts, light / dark, accent; on Linux the current desktop's theme. Settings are a
  plain native window. The card: a non-activating panel with the system's material, like Look Up or Spotlight.
- **Card:** under the selection, on the screen with the cursor, kept inside its edges; it can be dragged anywhere
  (an option keeps a dragged card open, as pinned). By the text: a word — header, dictionary first; an article and its
  noun ("die Konjugation": the pack's header of the noun starts so) — the noun's word card (as InkPeek's); a phrase (up to 8 words, one sentence: InkPeek's `Kind.of`) — translation first, word by
  word in Dictionary; a passage — its
  translation only (its text in one line above it). At most 45% of the screen high, the rest scrolls inside; the card
  keeps its height while something loads, then fits what it shows (smaller too).
  The header has the card's whole width; every button is in the bottom row (InkPeek's): ← (an icon; its tooltip says where it goes), the method (its tooltip: how long the
  translation took, or that it was kept from before), a pager (‹ › and a section's "21–40 of 63" or the full
  entries' "1 / 3") on the left; copy (the translation, else the first dictionary line), the badge, ☆ and the pin on the right. A cut header (InkPeek's title) ends in "…"; a
  click shows it whole over the card at full width (a shadow, the card dimmed under it), selectable, at most half the
  height limit (then it scrolls); ▲ or a click on the card folds it. A word's header: up to two lines, under it one grey line of facts ("form: Häusern · among the 1,000 most frequent
  words · looked up 2 times"). The dictionary's line shows only the meaning when its headword is the header's; every
  line names its dictionary, also when it is the only one (InkPeek's: "einundvierzig — forty-one" from de → en says so
  when de → ru has no entry), and a click on it opens its full entry alone (← comes back to all of them). With full entries (Card → Article) the card shows one dictionary's at a time, ‹ › to the others in the
  card's order (InkPeek's ◀ ▶); there is no switch in the card. The badge is codes only ("de → ru", "ru", "fr → ru"); when the packs
  offer a choice it is a menu: the text's language (the packs' into the answer) and the answer language — a pick looks
  the text up again. A copy button next to the translation and the dictionary's line.
  Text tabs (a line under the open one) Dictionary · Translate (· Analysis · AI, Context · AI when AI is on — see AI below). Translate shows one method with its name; the others are a switch (a switch
  translates again and is kept for the next cards), unavailable ones dimmed with the reason. A slow method keeps the card's height, no jumps.
  No selection → an input field in the card (it takes focus only on a click), under it the last 5 lookups (↑↓, Return).
- **AI** (optional, InkPeek's AI layer; off by default): a provider in Settings → AI — Claude (Anthropic Messages API),
  OpenAI, OpenRouter, an OpenAI-compatible server (presets: LM Studio, Ollama, llama.cpp, vLLM on this Mac, Groq,
  DeepSeek, Qwen, Mistral, Gemini), or a program on this Mac: Claude Code (`claude -p`) or Codex (`codex exec`), run as
  a child process with its own login. InkPeek's three requests, each answered as one JSON object, word for word its
  prompts (so the answers' versions, Java's `hashCode` of the original prompt, are the same and synced answers match):
  **Quick** (AI translation: base, article, plural, part of speech, forms, irregular, form, meanings, translation),
  **Analysis** (Grammar, Words; extra: related words, synonyms) and **Context** (Explanation, Examples; extra: idioms,
  origin). The card's tabs **Analysis · AI** and **Context · AI** (only the modules that are on) ask only when opened,
  the open one first and, with "ask the others at once" on, the others with it; **AI translation** is a Translate method
  ("AI · <model>" in its menu: kept for the next cards as Card → Opening's AI translation, as an offline method picked there brings Opening back to the offline translation), or what a phrase opens on (Card → Opening: AI translation, Analysis,
  Context — an AI choice asks on every opening). "Thinking…", then the answer as light Markdown (**bold**, *italic*,
  lists) under the app's headings, or a short actionable error (InkPeek's AiErrors: no network, server unreachable, the
  service refused — network, VPN or key —, key rejected, limit, credits, no key, no model, the server of one's own does
  not answer, the program was not found); a failed tab asks again when opened. Answers are kept through the store
  (`ai.put`, sections `quick` / `analysis` / `context`, `lang` = the answer language's English name, as InkPeek) and
  come back offline; Notes shows a quick answer's line when nothing else is saved. The answer language is Translation's;
  the text's language from the packs goes along as a hint. Least reasoning per host as InkPeek (Claude: effort low,
  thinking off — `between_tools` on Sonnet 5.5, none on Opus 5.5 / Fable —, a 400 asks once more plainly and is
  remembered, refusal fallback on the models that offer it; OpenAI-compatible: the host's "no reasoning" field, then a
  weaker one, then none, JSON mode then without; what worked is kept in settings.json per host and model); 45 s
  timeout, 120 s for a server of one's own. The API key is in the macOS Keychain (one item per provider), given to the
  core per request: never in settings.json, logs, snapshots or the UI. Data sent: only the text and the prompt.
- **Keys:** ⌥D the selection, ⌥A input (both changeable, conflicts checked), ⌘P pins the card; Esc and a click
  outside close it. ⌥D with a card open: another selection → its card at once; the same one or none → closes.
  Esc and ⌘P are hotkeys only while a card is open and not pinned. The card's own keys work only while it has the
  focus (a hotkey would take them from every app): ←/→ switch tabs, ⌘S is ☆, ⌘. reads aloud, Delete or ⌘[ goes back.
- **Other ways in** (all go to `lookup`): a macOS Service "Look up in LexiPeek" (context menu of any Cocoa app; the
  system hands over the text — no Accessibility, no clipboard) and a URL scheme `lexipeek://lookup?text=…` (a
  one-line PopClip extension uses it); `lexipeek://input` opens the card with its input field.
- **Icon at the selection** (an option, on by default): after a drag or a double / triple click in another app, the
  selection is read by Accessibility (never by Cmd+C: the clipboard is not touched) and a small icon appears next to
  the cursor; a click on it opens the card; it goes after a few seconds, a click elsewhere or a key. **Beside the icon**
  (M12, off by default): a word's first translation, or also a phrase's translation as its card opens on it (offline or
  AI), on one line next to it.
- **Per-app rules:** apps where the hotkey and the icon do nothing. An app that does not show its selection to
  Accessibility gets the card's input field with a line saying so (no ⌘C reading: it would touch the clipboard).
- **☆ in the header** (★ when saved, a click or ⌘S toggles): a word is saved as its base form (InkPeek's `saveKey`:
  the pack's headword; "das Haus" → Haus when the pack's header starts so), a phrase or passage as it is, with one
  short line: the dictionary's first line of a word, else the translation shown. ★ also when the text itself was saved.
- **The LexiPeek window** (desktop's own, not InkPeek's; menu bar → Open LexiPeek ⌘O): a sidebar — **Look up** ·
  Notes: **Words** · **Phrases** · **History** with counts · **Help** (InkPeek's ?
  page in desktop form, `help_view`: topics — getting started, the card, packs, translation methods, other
  dictionaries, AI, what is sent, Notes — InkPeek's texts where they say the same, each topic with its settings
  pane; also the app's Help menu, ⌘?); under them what is in
  memory, Settings… and About — and the page (empty Look up: a short hint, the hotkeys). Every window opens in the
  middle of the screen with the cursor. Look up: a
  field on top (focused on open; it grows to a few lines for a pasted text, Return looks it up), its card drawn in the
  window as in the pop-up (same rows, ←, ☆, badge menu, methods; its tabs a segmented control as Settings', the footer
  right under the text; no height limit, the page scrolls): a pasted
  paragraph is a passage card with its translation. Notes (`notes_view`): newest first, 50 a page with a pager (InkPeek's); a row is the text and one line (the saved
  line, else the newest kept answer, else "—"), History also its looks; an open card's ★ follows Notes; a click opens it in Look up, ✕ removes, "Clear history…"
  (asks) under History; a row that went to Anki has a small mark (no TSV: Anki is Settings → Sync → Anki's binding).
  Backups are in Settings → Sync → Sync, with the folder, its state and this device (id, name): **Export…** — the whole store (saved, history, AI answers) as
  one SQLite file with InkPeek's tables and columns (`lexipeek-backup-<date>.db`, `VACUUM INTO`); **Import…** — a
  backup of ours or InkPeek's (an older one too: the columns both have) adds what this computer does not have, as this
  device's log lines (a text the logs do not know keeps its dates, another one gets now). A copy a day in
  `<data>/backup/` (`lexipeek-<date>.db`, the last five), at launch.
- **Menu bar:** Open LexiPeek ⌘O · Recents (5) · what is in memory ("In memory: OPUS-MT
  de → ru · 410 MB", "unloads in 3 min", Unload now) · language pair · Settings… ⌘, · Quit.
- **Settings:** InkPeek's sections and their tabs (its `MainActivity` and `*Settings.kt`), as toolbar tabs of a
  standard settings window (**General** first, as macOS settings), each with its sub-tabs (a segmented control): **Languages** — Packs · Translation (answer
  language, Mozilla's English in between, the methods as InkPeek's cards — Off first (dictionaries only; Translate is
  the AI translation when AI is on, else says so), then what each does, what it needs for the
  installed pairs and whether it is downloaded, pairs no model covers, why this machine cannot run it; a click picks
  one, its Download button fetches its models with progress) · Other dictionaries (a folder, InkPeek's catalog of public
  sources, import; order, on / off) · **Card** — Opening (what a phrase opens on, as InkPeek's `phrase_open`; History — off: nothing
  of what is opened is written, no look, no kept translation or AI answer, as InkPeek's; the icon at the selection and
  what is beside it; a moved card stays) · Article (the dictionary view: short line or full entry, the header's grammar, the sections shown,
  dictionary order) · Appearance (the theme of the card and every window: as the system, light, dark; desktop: width,
  text size, font: the 4 kinds or any installed family, height limit) · **AI** — Connection (provider, the server's address
  or the program, the key, the model — typed or "Choose…" from the provider's list with a filter and "free only" —,
  the answer language (a link to Translation), the general style ✎, "Check": one short request) · Modules (AI
  translation, Analysis' and Context's parts each on / off with ✎ to edit what it asks for, "ask the others at once",
  every prompt back to the original) · **General** (InkPeek's ⚙ page in desktop form) — System
  (Accessibility, open at login, the app's language; how long a model stays in memory sits beside its model: Languages →
  Translation under the methods — 1, 5, 15 min, 1 h, until quit, 5 min by default —, Read aloud for the voice model) · Hotkeys (the two hotkeys, per-app rules). The icon at the selection and "a moved card
  stays" are on Card → Opening. **About LexiPeek** is a window of its own (menu bar under Settings…, the app menu, the
  window's sidebar), two tabs: About (version, "Check now", links) · Licenses (the packs'). Every pane's rows come from the core's `views`; "Set Up…" while no pair is installed.
- **The app's language** (General): the UI in the packs' answer languages (en, ru, de, fr, es, it, pt, pl), as
  InkPeek's; "As the system" by default — the system's language when it is one of them, else English. A new install also
  answers in it (an existing settings.json keeps its answer). Every text of the core's `views` and of a shell comes from
  the core's table; dictionaries and the card's articles are data, not translated.
- **Anki** (Settings → Sync → Anki, next to the sync folder's tab): a binding, not a button — nothing in the card.
  Through Anki's add-on AnkiConnect (its API version 6 at `http://127.0.0.1:8765`; any AnkiConnect speaks it); the tab
  says how to set it up (install Anki, Tools → Add-ons → Get Add-ons, code 2055492159, restart, keep it running; on
  Android InkPeek sends to AnkiDroid) and its connection line names the step that fails (Anki not running, the add-on
  missing — Anki runs but nothing answers —, an API key wanted). Once on, saved words, saved phrases (passages too) and,
  when on, the history go to Anki by themselves while it runs, each into its deck — `Peek::Words`, `Peek::Phrases`,
  `Peek::History` (each on or off, picked from Anki's decks or typed, made on the first send; the history off by
  default) —, as notes of the note type **Peek** (Front · Back · Audio · Example · Key; "Peek": InkPeek shares the
  binding through AnkiDroid later). Key = the answer language + the first 32 hex digits of sha256 of InkPeek's lookup
  key of the text (`h-` before a history note's): a change of an entry updates its note (found by Key), a note deleted
  in Anki is added again, never a duplicate. AnkiWeb merges by a GUID neither app can set, so LexiPeek and InkPeek
  sending before a sync make two notes of one Key: every 10 min (and on Send now) both apps keep the oldest `Peek` note of
  each of their Keys (with another's Audio when its own is empty) and delete the others, each merge in `anki.log`; the
  tab says to sync Anki with AnkiWeb before turning the binding on when InkPeek is used too. **Audio for every note**: its kept reading, else Read aloud makes one for
  it (one at a time in the background, the text's language and the voice setting, a ▶ reading first; the model goes by
  its idle time), as `lexipeek_<Key>.wav` in Anki's media; without the voice model notes go without audio (the tab says
  so, with a way to Read aloud) and get it once the model is there. What could not go waits and goes when Anki answers
  (tried again every 15 s; a note Anki refused waits for a change or **Send now**). The tab shows per deck how many
  are in Anki, wait, wait for audio. "Sync after sending" (off) asks Anki to sync with AnkiWeb. The record of what went
  is `<data>/anki.json` (Key → a digest of the fields; per computer, like Anki's collection); Notes marks a row that
  went. **Check** reads only (version, decks, note types). AnkiConnect's `apiKey`, when set, is kept in the Keychain /
  Credential Manager. A snapshot run never sends. No TSV export: this binding replaces it.
- **About and updates** (the About window): version, MIT, links to the repo and InkPeek, the packs' licenses (Wiktionary
  CC BY-SA, Mozilla MPL-2.0, OPUS-MT CC BY 4.0, Hy-MT2 Apache-2.0). "Check now" asks GitHub's Releases API for LexiPeek's
  latest release — only on that click; none yet → "No releases yet", a newer one → a link to its page.
- **Other dictionaries** (Languages → Other dictionaries; InkPeek's own StarDict dictionaries): `<data>/dicts-own/`
  (imported, downloaded) and folders the person adds (KOReader's, GoldenDict's: read in place, never written). One list
  of every dictionary, packs and others, in the card's order (drag or ↑ ↓; not ordered ones after them, the packs
  first, by name); an own one has on / off, an imported one ✕ (its files deleted). Their articles go in the card in that
  order with InkPeek's short meaning as the line ("Haus — house, home": WikDict's translations of the first part of
  speech, Wiktionary's first sense, Mueller's first line without its marks; up to the first ";"); the full entry is the
  article's HTML. The gloss of a phrase takes an own dictionary's first meaning too. "Import…" takes StarDict files
  (a picked one brings its siblings) or archives (.zip, .tar, .tar.gz, .tar.bz2, .tar.xz, .tar.zst), each dictionary
  once. "Catalog…": InkPeek's public sources (WikDict, Wiktionary by xxyzz, FreeDict; each can be off, what it gives
  written under it, as InkPeek's), into the answer language first, WikDict's recommended (★, its legend above the
  list, the rows stronger), a filter, one download at a time with progress, ✓ while a
  dictionary it brought is on disk. Settings: `dicts` in settings.json (order, off, folders, sources_off, got).
- **First run** (a window of its own, at launch while no pair is installed, or Accessibility is off and it was never
  finished; again from Settings → Translation): why Accessibility → open System Settings → continue by itself when
  granted (no restart; "Later" skips it) → pick the first pair (answer language: the system's when the packs offer it,
  else English; the text's language from a list by the packs' levels) and download it with progress → "select a word
  and press ⌥D". Each download is listed before it starts — the file, its size, where it comes from (host and first
  folders: `github.com/kafeg/inkpeek`) —, the packs list's too.

## Milestones (each: spec → code → check → commit, stop)
Done: **M0 Engines** (CMake + vcpkg, engines at InkPeek's pins, `lexipeek-cli`, bench; CI on three OSes) · **M1 Core**
(packs, StarDict, header, gloss, separable verbs, language by the dictionaries, methods with reasons, the log and
SQLite, settings) · **M2 macOS app** (menu bar, ⌥D / ⌥A, the icon at the selection, the card by kind of text,
Service, URL scheme, settings, packs) · M3–M5 and M7 (below) · M6 Windows except what `TODO.md` lists.

Parity with InkPeek first, then the other OS, then a release when the owner says so:
- **M2.1 Debts.** The card's view model in the core (`views`: tabs, the open one, labels, every state's text — the
  shell only draws it); a Swift-friendly facade (plain structs, polled progress; no logic in `mac/Bridge`);
  `Core::configure(settings)` instead of rebuilding the core; offline answers versioned by the models' sha256 (as
  InkPeek); log compaction; `scripts/snapshots.sh` — the app's own snapshots of a fixed set of cards (word, phrase,
  passage, same language, no pack, long list, full entry) and of every settings pane, looked at before each hand-over.
- **M3 Card parity.** ☆ save (a word as its base form), Notes (Words · Phrases · History: open, remove, clear), the
  full entry with "←", its sections (related, synonyms, antonyms, expressions, IPA, origin, forms from `.rel`), "form
  of …", frequency and looks, Mozilla's English in between (a setting), first run: pick a pair and download it.
- **M4 Dictionaries and settings parity.** Own StarDict dictionaries (a folder, InkPeek's catalog of public
  sources, import), dictionary order and on / off; settings in InkPeek's sections (Languages · Card · AI; Notes in the window) in
  desktop form; the UI in the packs' answer languages (en, ru, de, fr, es, it, pt, pl); updates and About.
- **M5 AI** (done). InkPeek's AI layer: AI translation, **Analysis** (Grammar, Words), **Context**
  (Explanation, Examples); providers as in InkPeek (Claude, OpenAI, OpenRouter, an OpenAI-compatible server) and CLI
  providers (`claude -p`, `codex exec`); editable prompts; answers cached through `ai.put`.
- **M6 Windows app.** The Mac app's UI and UX as they are (frozen before the port), drawn by a Qt Widgets shell (`qt/`,
  qtbase only: gui, widgets, png, concurrent; static on Windows through vcpkg's manifest feature `qt`, option
  `LEXIPEEK_QT`, off by default since M8). The shell draws the core's views and carries out its steps, as
  `mac/` does: the card (`card_view`, `CardNav`; a frameless tool window that takes no focus, at the selection, the
  bottom row, the whole title over the card), the tray icon and its menu (the menu bar's), the LexiPeek window, Settings
  (the sections as tabs, their sub-tabs, the core's rows), About, the first run. Platform parts per OS behind small
  interfaces: Windows — hotkeys (`RegisterHotKey`), the selection by UI Automation (TextPattern; never the clipboard),
  open at login (the Run key), the AI key in the Credential Manager, the icon at the selection (a low-level mouse
  hook); Linux later. Snapshots: `lexipeek-qt --snapshots <dir>` draws the same cases as `make snapshots` on Qt's
  `minimal` platform (no window anywhere), on any OS. AI models: llama.cpp on the CPU (AVX2, FMA); a GPU through
  Vulkan later. Install: the program itself, per user, nothing else needed — started from elsewhere (a download) it offers
  "Install" or "Just Run"; installed: `%LOCALAPPDATA%\Programs\LexiPeek`, a Start menu shortcut, an entry in
  Settings → Apps (Uninstall removes the program, the shortcut, the Run and `lexipeek://` entries; language packs,
  dictionaries and notes stay in the data folder, which the question names); `--install` / `--uninstall --yes` for
  scripts. Signed when there is a certificate.
- **M7 Languages you learn** (InkPeek's milestone 21 and its `formats.md` note: the same meaning, the same AI
  prompt paragraph and versions). A text already in the answer language is shown in ONE language the person learns
  (the owner simplified it from two). **Setting:** `settings.json` `"study": {"ru": ["de"]}` — per answer language, a
  list of one kept for compatibility (an older list keeps its first), none by default (off); per computer, not synced.
  Languages → Translation, right under "Translate into": "Text already in <the answer language's name>", a choice:
  Off and each X whose dictionary `dict-<answer>-<x>` is installed (by name); those in the packs list without it are
  named in the about ("No pack ru → de yet: get it in Packs").
  **When:** that language's pack answer → X is installed and the text is in the answer language (language id with the
  answer language as one more candidate: fastText, else the packs from it that know more of the words). **Card:** a
  passive direction "ru → de" under the title, no badge (no menu), no headers or pager. **Dictionary** — a word: the
  line of the pack answer → X (a click: its full entry alone, ← back), then up to 5 translated words of that line's
  meaning (notes in brackets dropped, each once: InkPeek's `Study.words`), each with its own header and frequency band
  from the pack X → answer ("das Haus (Hauses, pl. Häuser) · among the 1,000 most frequent words"; the word alone
  without it), a click opens its card (← back); full entries (Card → Article) are not used here. A phrase: word by
  word through that pack. **Translate:** the offline translation answer → X (the method of Settings → Translation or
  the one picked in the card when it covers the pair, else the first that does; none: why). History and ☆: its line
  or translation, its `lang` that language. **AI** (AI translation, Analysis, Context): InkPeek's `Ai.STUDY`
  paragraph after the prompt; answers kept under `java_hash(prompt + "\n" + the paragraph with the language's English
  name)`. Off: every card as before, the same AI versions. Help: "Languages you learn" under translation.
- **M8 Native Windows shell** (the owner's decision: Qt's look is not Windows 11's). `win/`: WinUI 3 through the
  Windows App SDK, C++/WinRT, unpackaged and self-contained (the program and its runtime in one folder; no install of
  a runtime, no Store). The same screens and steps as `qt/` and `mac/`, drawn by the system's controls: the card (a
  borderless window that takes no focus, at the selection; Mica/acrylic background, the theme's corners and shadow),
  the LexiPeek window (`NavigationView`: Look up · Words · Phrases · History · Help; Settings and About at its foot),
  Settings as Windows Settings draws them (`NavigationView` sections, setting cards: `ToggleSwitch`, `ComboBox`, the
  core's rows), the first run, About, the tray icon (Shell_NotifyIcon) and its menu (`MenuFlyout`, as Windows 11's own
  tray menus: its look, light and dark, the icon font; a Win32 popup menu stays light in dark mode). Platform parts are
  shared with `qt/` (`platform/`: hotkeys, UI Automation selection, Credential Manager, Run key, per-user install — the
  WinUI build copies its folder —, single instance), behaviour unchanged. Built by phases (`TODO.md`). Windows 10 1903 and later (the UTF-8 code page of the manifest: non-ASCII paths; an older one is refused at start); the look is Windows 11's. Snapshots: a window rendered to PNG
  in a signed-in session (`--snapshots`, the same cases). Releases: an installer (Inno Setup, `win/LexiPeek.iss`: for
  this user, no admin, into the folder the exe's own install uses, the Start menu, an uninstaller; LexiPeek starts at
  the end, so the first run opens) and a zip of the folder (the exe offers to install itself). Done when every screen and step of the Qt shell works on Windows 11; then `qt/` is Linux only.
- **M9 Read aloud** (the owner's decision: no Piper; the natural voice is Qwen3-TTS
  Base 1.7B, which clones a native speaker's voice from a short clip and its exact text — single words come out right,
  where the built-in speakers babble after them. The system voices M11 adds are the other engine, not its replacement).
  Off by default; one ▶ in the card.
  **Engine:** qwentts.cpp (`engines/qwentts`, a pinned commit: it has no tags) on its own ggml fork, built as its own
  shared library (`libqwen.dylib` in the app's Frameworks, `qwen.dll` beside the exe) that exports only its C ABI
  (`qt_*`): its ggml stays inside it — llama.cpp's ggml is another copy, the two cannot be linked into one binary. Not a
  separate program (`tts-server`): the core would start processes and talk over a local port (OS calls,
  a listening socket); the library gives the same separation, a reading cancelled within a frame (~80 ms), the voices as
  latents in memory, and unloading is freeing its context. Metal on macOS, Vulkan on Windows (the system's
  `vulkan-1.dll`, else the CPU); "On the GPU" off: the CPU. Built in CI: macOS with the app, Windows with Vulkan; Linux
  not yet. **The model** (Apache-2.0) is the one exception to "everything from InkPeek's packs" (InkPeek will never read
  aloud): `qwen-talker-1.7b-base-Q8_0.gguf` (2.08 GB) and its codec `qwen-tokenizer-12hz-Q8_0.gguf` (0.29 GB) from
  Hugging Face's `Serveurperso/Qwen3-TTS-GGUF` at a pinned commit, each checked by its sha256, into
  `<data>/tts/`, downloaded only from Settings → Read aloud (resumed, progress), removable there.
  **Voices:** in the app (kilobytes; no recording ships): per language the packs answer in (de, en, ru, fr, es, it, pl,
  pt) one female and one male native speaker — a clip of 5–12 s pre-encoded by qwentts.cpp (`qwen-codec --talker`) into
  its speaker embedding (`.spk`) and codec codes (`.rvq`), with its exact text: M-AILABS (LibriVox readings, its free
  licence), pt from Mozilla Common Voice (CC0); `core/src/speech/voices/SOURCES.md` and THIRD_PARTY_NOTICES.txt. Each
  picked out of 2–6 candidates by 20 single words read and transcribed (whisper large-v3-turbo; the word and nothing
  after it): en 20/20 both, it 20/20 both, ru 19 and 20, es 20 and 19, de 18 and 19 (the misses homophones: Stadt →
  "statt"), pt 19 and 17, fr 17 and 15 (plurals and hyphens counted as right), pl 9 and 9 — the model does not speak
  Polish: its words come out mangled (kept: the owner's decision). One switch Female · Male for every language; the voice is the text's language's. **A voice from
  a recording** ("Voice from a recording…": a WAV and what it says, its language): encoded on this computer into
  `<data>/voices/` (latents and text; the WAV is not kept), listed first for its language and used for it while on;
  Such a voice is never shipped or synced (a recording is someone's voice).
  **What ▶ reads** (the core decides, `card_view`'s `read`: text and language; the shells only play): a text in another
  language than the answer — a word as its headword without the grammar in brackets (gescheitert → "scheitern", "das
  Haus"), a phrase or a passage as itself; a text in the answer language with a language you learn — on Translate the
  translation into it (once there), on Dictionary the first translated word's headword, and each translated word's row
  has its own small ▶; else no ▶. Languages the model does not name (pl) are read with its "auto".
  **▶'s menu** (`card_view`'s `read_menu`), only for a word whose headword has forms in brackets: *Word only* (the
  default) or *Word with its forms* — the headword and what the brackets hold, without the pack's abbreviated markers
  ("das Haus (Hauses, мн. Häuser)" → "das Haus, Hauses, Häuser"; a marker is the only word there ending in a dot, in
  every pair, so the reading is the same whichever language the pack reads into and the kept WAV is shared). A pick
  reads at once and stays for the next cards (`speech.forms`, which only this menu sets: `app::pick_read`, kept by
  `app::save`); off the default ▶ itself carries a small + (`read_marked`, while it is ▶ and not a phase) and its
  tooltip names what it reads, so the choice is seen without opening the menu; the note's own reading, and Anki's Audio with it, is always the word itself.
  **Card:** ▶ in the bottom row on the right (before copy); a press shows the reading's phase in ▶'s own place, one size
  (nothing in the card moves): the model loading (an hourglass; Windows a clock), the reading being made (a sound wave;
  Windows a speaker), ■ while it plays; a press on any of them stops. ⌘. (Windows Ctrl+.) the same, a key of the card
  (while it has the focus), not a hotkey. A failure is a line with Settings → Read aloud. ☆ keeps the note's own reading
  (the header's ▶ on Dictionary, else on Translate; not a row's ▶) with the note: a copy in its folder
  `<data>/readings/saved/<sha256 of the note>/`, never pruned; one made later for a saved card too; un-saving or removing
  the note deletes only its own copies (two notes may read the same text). The menu (menu bar, tray)
  names the voice model while it is in memory, with its own Unload Now. Read aloud off (the default): no ▶; on without the model: a press says what to do
  (the line and its button).
  **Readings:** one at a time for the app; a newer press cancels the one being made. The model stays for its own time
  after its last reading (Settings → Read aloud: 1, 3, 5, 15 min, 1 h, until quit; 3 min by default — it holds ~3.5 GB
  and is used now and then; a reload takes ~15 s), then is freed; it is not the one heavy translation model: they may
  be in memory together. Each reading has a length limit by its text
  (twice the time to say it slowly, plus 2 s: a word that runs on stops after seconds), a fixed seed (the
  same text and voice give the same audio), and is kept as a WAV in `<data>/readings/` by the hash of model, voice,
  language and text: the same reading is never made twice (the newest 2,000 kept).
  **Settings → Read aloud** (a toolbar section of its own; M11 puts the engine's choice under the switch and draws
  the rows below it only for the natural voice): Read aloud on / off; the model (its size, the memory it
  needs, downloaded or Download with progress, Remove); On the GPU; how long it stays in memory; Voice: Female · Male; own voices (language, what it
  says; on / off, ✕) and "Voice from a recording…". Shells: macOS plays the WAV (AVAudioPlayer); Windows by PlaySound
  (built in CI, not yet run on a desktop); the Qt shell (Linux) none.
  **Measured** (Apple M2 Pro, 32 GB, Metal, model files in the file cache): the first load 15.7 s; a word 1.2–1.7 s (0.9 s
  of audio), a sentence of 50 letters 2.9 s (3.4 s of audio); a kept reading 6 ms; the process's peak 4.0 GB while it
  reads (5.4 GB with the load of the first reading). The first reading after a build ~3 s more (Metal's pipelines).
  Windows 10 VM, 4 cores, no GPU (the CPU, qwen.dll's Vulkan finds no driver): load 2.3 s from the file cache; a word
  8.5–10 s, a sentence 15 s; peak 5.7 GB.
- **M10 Linux** (x64; the owner: "publish for Linux too"). The Qt shell (`qt/`) with Linux's OS parts
  (`platform/linux/`); small on purpose. It runs as an X11 client, on Wayland through XWayland: only X11 lets a window
  stand at the cursor. **Hotkeys** Ctrl+Alt+D and Ctrl+Alt+A (Super for ⌘): X11 by `XGrabKey`; Wayland by the XDG
  GlobalShortcuts portal where the desktop has one (KDE Plasma, GNOME 48+: the desktop asks once to bind them), else a
  shortcut of the desktop runs `lexipeek --lookup-selection` (or `--input`), which hands it to the running LexiPeek;
  Settings → Hotkeys and Help say so, with the program's path. The card's Esc and Ctrl+P while it is open: X11 only.
  **Selection:** the PRIMARY selection only (X11's, which XWayland shares with Wayland apps; else `wl-paste --primary`
  when installed); the clipboard is never touched. Its place is unknown: the card opens at the pointer. **One instance:**
  a socket in `$XDG_RUNTIME_DIR` (the same user only). **Tray:** Qt's tray icon (StatusNotifierItem over D-Bus, else
  XEmbed); GNOME shows it with the AppIndicator extension (Ubuntu's default); with no tray a second launch opens the
  window. **Open at login:** `~/.config/autostart/dev.kafeg.lexipeek.desktop`. **Keys** (AI, AnkiConnect): the Secret Service
  through libsecret, loaded at run time; without it a file only the user can read (`$XDG_CONFIG_HOME/LexiPeek/keys.json`,
  0600), and Settings says so. **Data:** `$XDG_DATA_HOME/LexiPeek`. **`lexipeek://`** and the app menu entry:
  `~/.local/share/applications/dev.kafeg.lexipeek.desktop` (`MimeType=x-scheme-handler/lexipeek`), written at each launch with
  where the program is. **Not in it:** Read aloud (no ▶ in the Qt card; the natural voice is not built for Linux
  either, and M11's system voices wait for that ▶), the icon at the selection, the selection's place, a GPU for the AI model. **Release:** `LexiPeek-Linux-x64.tar.gz`, the folder `LexiPeek/`:
  `lexipeek` (Qt linked in, built on Ubuntu 22.04), `lib/` (what desktops may lack), `lexipeek.png`, the notices;
  release.yml's Linux job is `linux.yml` (by hand: its dry run).
  Nothing to install: unpack and run; `lexipeek --uninstall` removes the menu entry, autostart and the link handler
  (packs and notes stay). Texts: a key's `@linux` text, else its `@win` one (Ctrl, "this computer").
- **M11 System voices** (the owner, after M9 shipped: waiting for the engine to load and then make the audio is far too
  long for looking a word up — 15 s and 1.5 s against the system's none). Read aloud gets a **choice of engine** in
  Settings → Read aloud, right under its switch: **System voices** (the OS speaks the text itself: at once, in every
  language it has, nothing to download, no memory held) · **Natural voice** (M9's). The system ones are what Read aloud
  is turned on with; an install that already has the model keeps the natural voice (`load_settings`: no engine in
  settings.json and the model in `<data>/tts/` → natural). The rows below belong to the natural voice and are drawn only
  for it (the model, On the GPU, how long it stays, Female · Male, own voices and "Voice from a recording…").
  **The core decides, the shell speaks:** what ▶ reads, its menu and the eight languages are M9's, unchanged; with the
  system engine `CardSession::read` makes no reading — no model, no file, none of the phases — and hands the shell the
  text and its language (`take_say`), which the OS says. ▶ is ■ at once and comes back when the OS says it ended
  (`played`); ⌘. and a press on ■ stop it. An OS with no voice for that language: the card's line says so, with
  Settings → Read aloud (the shell calls `said_failed`, the core writes the line — where an OS installs its voices is
  a `@win` / `@linux` text of that key).
  **Shells:** macOS `AVSpeechSynthesizer` (`Player.swift` beside the WAV player: the language's voice, bettered by an
  enhanced or premium one where the person installed it, never a novelty voice); Windows SAPI 5 in `platform/`
  (`os::speak` / `speaking` / `stop_speaking`: the first voice token whose languages hold that primary language, said
  with `SPF_ASYNC` and polled), so the WinUI and the Qt shell share it.
  **The natural voice keeps the files to itself:** a reading kept in `<data>/readings/`, ☆'s own and Anki's Audio need a
  WAV, and a system voice is said and gone — with the system engine a note's Audio waits exactly as it does without the
  model (`make_now` → later), and the Anki tab says so.
  **Not in it:** picking one of the OS's voices, or its rate — the language's default voice, said as that OS says it;
  every OS has its own list and its own place to set it, and the text of the engine's row names that place. **Linux
  reads nothing yet:** the Qt card has no ▶ at all (M10), and giving it one is its own step; `platform/linux` then says
  the text with `spd-say -w` (speech-dispatcher), else `espeak-ng`, as a process like `wl-paste --primary` is.
- **M12 A line beside the icon** (the owner: the meaning without opening the card). Card → Opening, under the icon at
  the selection (and only while it is on), a menu **Beside the icon**: **Nothing** (the default: the icon alone, as before) ·
  **A word's translation** · **Words and phrases**. A ladder, not two separate cases: the third choice translates every
  selected phrase as its card would (a translation model: memory, a few seconds of CPU; with Opening on AI: one AI
  request per selected phrase), the second never does — so the cheap one is a choice of its own, and a phrase never gets
  less than a word.
  **A word:** the first translation of the card's first entry (its line after " — ", up to the first ", " or "; " outside
  brackets: "das Haus (…) — дом, здание" → "дом"), from the dictionaries only. Under the menu while it is not Nothing,
  **Grammar in the line** (off by default): a word's line starts with its card's header, the card's own title
  (`card_view`: article, plural, verb forms — what the language's header has; Card → Grammar off: the base form), a
  form after itself as the card names it: "Häusern: das Haus (Hauses, pl. Häuser) — дом", "der Baum (Baum(e)s, pl.
  Bäume) — дерево"; a header that is only the word adds nothing ("двор"). Past 48 characters (about the 320 points
  below) the header's forms in brackets give way ("fand: finden (…) сильн. — находить"), then the header: the
  translation is never cut for it. Phrases are not touched. **A phrase** (Words and phrases): the
  phrase, or a passage of one sentence (our UAX #29), in the translation its card opens on, identical: the card's own
  choice, made by the same code (`first_state` / `card_asks` on the peek's card, with the shell's AI key). Card →
  Opening on the AI translation (and AI on, its key there): the line is the AI translation (the quick answer's
  translation line) — the person chose AI twice, here and in Opening, so each selected phrase is one AI request. Else
  the offline translation, by the method the next card uses — the one last picked in a card's menu (kept as Settings →
  Translation's) or set there, else the first available. AI that cannot be asked (no key) falls back to the offline one,
  as the card does. A word no dictionary knows goes the same way. More than one sentence, a text in the answer language,
  nothing to translate with (no method, no AI), an error: the icon alone.
  **Nothing is written:** a peek is not an opened card — no look in History, no kept translation or AI answer
  (`Source::peek`); one kept earlier comes back at once. The last peek's translation or AI answer stays in memory, done
  or on its way, so a click on the icon opens the card with it (and the card keeps it as any card's, History on); a
  click while it runs waits for it: nothing is translated or asked twice. An AI request the peek sent goes on after a
  newer selection (a card may be waiting for it); a failed one is asked again by the card.
  **Drawn:** one line right of the icon, in the system's font, cut with "…" at the end past 320 points (about 40
  characters) (the whole line in its tooltip); "…" dimmed while the translation runs; the whole frame is the button
  that opens the card. With a line the icon goes after 8 s instead of 4; while its "…" shows it stays (a slow method or
  AI's answer is still seen), and its time starts when the line arrives or comes back empty (`PeekView::life`, one rule
  for every shell); a click elsewhere, a key, a scroll or a new selection still closes it at once. A newer selection drops the older peek: its translation is skipped when it has not started, else ends unseen.
  **The core decides** (`Core::peek`: the line or a card to translate or ask AI about; `Core::translate` / `Core::ask`
  give a card the peek's result; `app::Peeker`: polled by the shell, its look-up and translation on the card sessions'
  queues — one model in memory, one translation at a time for the process);
  Mac (`SelectionIcon.swift`), Windows' WinUI (`selection_icon.cpp`) and its Qt build. Linux has no icon (M10), so no row.
- Then: releases (a `v*` tag → `.github/workflows/release.yml`: the macOS zip — ad-hoc signed until there is a
  Developer ID, then signed and notarised —, the Windows zip and the Linux tar.gz, with THIRD_PARTY_NOTICES.txt, on GitHub Releases;
  the update check stays on "Check now" only, never automatic) · AI models on a GPU (llama.cpp's Vulkan on Windows) ·
  sync in InkPeek (LexiPeek has it) · Linux: Read aloud (▶ in the Qt card, with M11's system voices), an AppImage or Flatpak.

## License
MIT. Packs keep their own licenses (Wiktionary CC BY-SA, Mozilla MPL-2.0, OPUS-MT CC BY 4.0, Hy-MT2 Apache-2.0); the
voice model Qwen3-TTS Apache-2.0, qwentts.cpp MIT, the voices' clips their sources' (THIRD_PARTY_NOTICES.txt).
