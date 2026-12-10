# LexiPeek

Pop-up dictionary and offline translator for the desktop (macOS, Windows, Linux): select text in any app, press a hotkey, a card opens at the
cursor. Desktop sibling of InkPeek, uses its language packs. Spec — `docs/spec.md` (source of truth).
Public repo (MIT): no secrets, keys, personal paths or IPs in commits.

## Stack
C++20 core with all the logic + a thin native shell per OS. `core/` — no UI, no OS headers; vcpkg: sqlite3,
nlohmann/json, libcurl, libarchive (zstd), hash-library, utf8proc, zlib, doctest (from M1: the spec's Stack); facade `core/include/lexipeek/` (plain types, Swift-importable).
`mac/` — Swift, SwiftUI + AppKit, XcodeGen, C++ interop (as panerail). `win/` (M8) — the Windows shell, WinUI 3 (C++/WinRT);
`qt/` (M6) — Qt 6 Widgets, the Linux app (M10) and Windows' fallback build (`LEXIPEEK_QT` off by default everywhere).
`platform/` — the OS parts both Windows shells share, and Linux's.
Engines as submodules at InkPeek's commits: Bergamot, PCRE2, fastText, llama.cpp; and Read aloud's qwentts.cpp (spec M9, not
InkPeek's: its own pin). macOS 14+, Apple Silicon only.

## Build and run
Submodules: `vcpkg/` (manifest mode, `vcpkg.json`, toolchain set in `CMakeLists.txt`), `engines/` (Bergamot,
fastText, llama.cpp, PCRE2 at InkPeek's commits), `tests/inkpeek` (InkPeek, test data and the engine pins).
- `make deps` — submodules (Bergamot recursively; not `--recursive` at the root: InkPeek's own engines are not needed).
- `make build` — CMake + Ninja into `build/`; the first build compiles the vcpkg ports and the engines (~8 min).
- `make test` — ctest: `core` (doctest, `tests/*_test.cpp`), `engine-pins`, `cli-usage`. Model tests run when
  `LEXIPEEK_MODELS` names a data dir with the models, else they say "skipped". **What tests what, where it runs:
  `docs/testing.md`**; a wait in a test is `until()` (`tests/temp.hpp`), never a fixed sleep.
- `make asan` — the same with ASan + UBSan on our code (`build-asan/`). `make bench` — `lexipeek-cli bench`.
- Packs: `lexipeek-cli packs list | status | install <id>… | remove <id>… | update [--base URL]` from InkPeek's `packs`
  release (sha256, resumable); layout as InkPeek's (`dicts/<id>/`, `models/<from><to>/`, `opus/<id>/`, `llm/<id>.gguf`,
  `langid.ftz`, `installed.json`). CI fetches packs with `scripts/fetch-models.sh` (cache key, runs before the build;
  it marks `installed.json` too), on Windows by `lexipeek-cli packs install` after the build.
  Default data dir: `~/Library/Application Support/LexiPeek` (or `LEXIPEEK_DATA`, `--data`).
- App (macOS): `make app` (core + `mac/` by XcodeGen, Release, into `mac/build.noindex/`: Spotlight skips it, one LexiPeek in Apps; version `<VERSION>.<git commit count>` as
  InkPeek's, the build number the count — Makefile's `VERSION`; signed with the local certificate when it exists — `scripts/create-dev-certificate.sh` once, then the
  Accessibility grant and Keychain keys survive rebuilds; `SIGN=<identity>` picks another), `make app-test` (Swift unit tests of `LexiPeekKit`), `make install`
  (into `/Applications` in place, refreshes Services, starts it). Check without Accessibility:
  `open "lexipeek://lookup?text=Das%20Haus"` or `lexipeek://input`.
- **UI check: `make snapshots`** (`scripts/snapshots.sh [out-dir]`, ~4 min) — the built app draws a fixed set of cards
  (word, full entries with sections, a section, a gloss word opened, phrase and passages on both tabs, long list scrolled
  to the end, passages with line breaks and lists, each method, same language, no pack, unknown, input, selection failed, no
  Accessibility, pinned, saved ★), the LexiPeek window (empty, a word, a passage, Notes' three pages) and every
  settings section × tab in its toolbar window (`settings-<section>[-<tab>]`) and the About window (`about`), the dictionary catalog (`catalog`: its listings from `tests/data/catalog` by
  `LEXIPEEK_CATALOG`, no network), light and dark, into `build/snapshots/index.html`;
  `UI_LANG=de scripts/snapshots.sh` runs it in that app language (`build/snapshots-de/`). **Look at every image before
  handing over UI work**. The run is invisible
  (accessory app, windows off screen, no menu-bar item, no hotkeys, never activated): it must never show a window on
  the owner's screen; a new card state → a new case
  in the script. How: `LEXIPEEK_SNAPSHOT=<dir>` (`Snapshot.swift`) — the app reads `lexipeek://…&snap=<name>[&tab=
  dictionary][&full=1][&open=<word>][&section=<key>]` (open: a word clicked in the card; section: entry 0's) from
  `<dir>/request` (not `open`: an installed copy would take the URL), writes `<name>.png`,
  `<name>-end.png` when the body scrolls, then `<name>.done`; `&save=1` presses ☆ once the card is final, `&pin=1` pins it, `&method=fast|direct|llm` overrides the method, `\n` in a
  case's text is a line break, `lexipeek://noaccess` the no-Accessibility card,
  `lexipeek://window?page=lookup|words|phrases|history[&look=…]&snap=<name>` shoots the LexiPeek window,
  `lexipeek://icon?text=…&peek=0|1|2[&grammar=1][&pending=1]` the icon at the selection with its line (`icon_cases`, Mac only); no Esc/⌘P/outside-click closing; packs symlinked from
  `lexipeek://firstrun?step=<access|list|list-error|pair|download|error|done|done-later>&snap=<name>` draws that first-run
  step (a second instance on an empty data dir, packs.json / installed.json copied in as the steps go);
  the data dir — **only the packs** (`link_packs` in `snapshot-cases.sh`, an allow-list; never the store, logs, device,
  settings, the index (the runs' own: `build/snapshot-index`), own dictionaries, readings, the person's sync folder or Anki),
  history empty; the app refuses a snapshot run whose data dir is the person's, links anything else, an index of theirs or names their sync folder (`app::isolated`, at start in all three shells). The
  main instance's sync folder is a fixture made for each look (`sync_fixture` in `snapshot-cases.sh`: an InkPeek reader,
  LexiPeek on Windows, an earlier Mac): Notes show their words, `settings-sync-sync` the folder's status line.
  Another `make install` (`pkill -x LexiPeek`) stops the run: it says so.
- **README images: `scripts/readme-images.sh`** (after `make app`, as invisible) — `docs/img/*.png`: English, de → en,
  Kafka's "Die Verwandlung", settings and a sync fixture of the run's own (only the packs linked), halved to 1×.
- **Selection check: `scripts/selection-test.sh`** (after `make app`, ~10 s, as invisible) — `tests/selection/<name>.html` selected in an off-screen
  WKWebView, read by `Selection.read(element:)` (`LEXIPEEK_SELECTION_TEST`, `SelectionTest.swift`; the range: `data-sel`, `<body data-from/data-to>`, `data-end-next`), compared with `<name>.expected`; PASS/FAIL table, way read, diffs.
- Own dictionaries: `lexipeek-cli dicts list | import <file>… | add-folder <dir> | remove-folder <dir> | on|off|remove <id> |
  catalog [filter] | get <url>` (`<data>/dicts-own/`, settings.json's `dicts`).
- Read aloud from the CLI: `lexipeek-cli tts status|download|remove` (the model into `<data>/tts/`), `say [--lang de]
  [--voice male] [--cpu] [--out F] TEXT` (a reading, its time), `say-bench --lang de < words.txt` (load, each reading, kept),
  `voices [add WAV --lang de TEXT | remove ID]`.
- CLI: `build/cli/lexipeek-cli translate --from de --to ru [--method fast|direct|llm] TEXT`, `langid TEXT`, `bench`, `merge FOLDER` (a sync folder), `history`,
  `ai quick|analysis|context TEXT | models` (Settings → AI of the data dir; the key from `LEXIPEEK_AI_KEY`).
- AI without a network or a key (tests, snapshots, the CLI): `LEXIPEEK_AI_REPLIES=<dir>` — `<dir>/<quick|analysis|context>.json`
  is the model's answer for every provider, `<dir>/status` (e.g. `401`) fails every request, `<dir>/models.json` the list.
  Snapshots: a third instance with AI on (Claude) and fixtures (`ai-*` cards: AI translation, Analysis, Context, an
  error; `settings-ai-*-on`, `settings-card-opening-on`); `&tab=analysis|context`, `&method=ai` in a case's URL. The
  same instance learns German and English for Russian (`study-*` cards, `settings-languages-translation-on`) and has
  Read aloud on (`read-*` cards, ▶ in `study-*`, `settings-read-on`).

## Code layout and gotchas
- `core/include/lexipeek/` — the facade (`mt.hpp`: `Translator`, `packs.hpp`, `core.hpp`, `views.hpp`, `app.hpp`);
  `core/src/<module>/` — one folder per module of the spec's Architecture, empty ones are stubs for their milestone.
- `core/src/l10n/`: the UI's texts, key → text per language in `<lang>.inc` (en ru de fr es it pt pl; InkPeek's wording and
  translations where the meaning is the same); `tr(key, {args})` with `{1}`…, `trn(key, n)` for counts (`key.one/few/many`
  or `.one/.other`), `digits`, `decimal`; `set_ui_language` is global (atomic). Every text of `views` and of Swift goes
  through it (Swift: `L.t("key")`, `L10n.swift`); a new key → all eight files. `tests/l10n_test.cpp` checks every key in
  every language with the same placeholders, every screen in every language, every `tr("…")` / `L.t("…")` key, and greps
  Swift for user-visible English literals. Data (dictionaries, the card's articles) is not translated.
- `core/src/views/`: `views` — what screens show: `card_view(Card, CardState)` → `CardView` (header and its style, badge,
  tabs and the open one, body rows per tab, every state's text and its `fix` button (the pane that fixes it), ☆, footer: ← (its tooltip says where), method menu, a pager: a section's pages or the full entries' dictionaries),
  `first_state`, Notes (`notes_view`, `remove_note`: Words · Phrases · History rows), the first run
  (`first_run_view(Manifest, installed, FirstRunState)` → step, texts, choices, progress; `first_run_at_launch`,
  `first_answer`, `has_pair`), the packs list (`pack_rows`, `missing_ids`, `freed_ids`, `answer_languages`, `packs_summary`,
  `pair_detail`) and Settings → Packs as drawn (`packs_view`: lines with their button and menu as `PackAction`s); `settings` — Settings' panes: `settings_view(section, tab, Settings, SettingsState)` → sections, sub-tabs,
  a pane drawn by its own view (packs, other) or rows (InkPeek's Rows: kind, key, title, one-line about, control),
  `settings_toggle` / `settings_choose` by a row's key; `about` — the update check (`update_check`: GitHub's latest
  release against this version; `app::check_updates` fetches it, only on "Check now"); `app` — the facade for
  Swift (`lexipeek::app`): data dir as a string, `Engine` (a copyable `shared_ptr<Core>`), `Download` (polled atomics),
  no `std::function` / `std::filesystem::path` / `std::optional` in what Swift calls.
- `Core::configure(Settings)` applies the answer language, method, the card's settings (`CardPrefs`: what a phrase opens
  on, full entry, grammar, `.rel` sections, width, text size, font, height limit — copied into each `Card::prefs`, honoured
  by `first_state` / `card_view`) to the next cards; `Core::reload()` after a
  packs change (dictionaries again, the held model freed). Fast through English keeps the English as the text's own
  `en` answer (InkPeek's); `Translation::english` is filled only with the `mt_english` setting. Offline answers: `ver` = `answer_version` (Java
  `hashCode` of the installed models' sha256, as InkPeek's `OfflineTranslation`), model field `bergamot`/`opus`/`llm`.
- `core/src/dict/` (InkPeek's `stardict/`): `stardict` (own sorted index in `<data>/index/<id>/`, `.dict.dz` by dictzip
  chunks), `library` (lookup across packs — the text's language's packs into the answer first, as InkPeek's ticked
  pairs —, heads, gloss (60 words, then a note), separable verbs (the clauses in the first 1,000 words), rank, a pack article's senses; the own dictionaries (`Own`: dicts-own and
  folders, off, order) after the packs, `found()` all on disk in order, `all()` those in use; `StarDict::pack()` by
  its root, not its folder name), `short` (InkPeek's `shortMeaning`, `head(hit)`: a pack's line or "word — meaning"),
  `importer` (libarchive: zip, tar + gzip/bzip2/xz/zstd; names leaving the folder skipped; `.ifo` copied last),
  `catalog` (WikDict / Wiktionary / FreeDict listings, ISO 639 codes and names, `download_dict` records `got`).
  `views/dicts`: Settings → Other dictionaries rows, edits of `DictSettings`, catalog rows; facade `lexipeek/dicts.hpp`. `core/src/text/`: PCRE2 wrapper, InkPeek's
  lookup key (NFC, no soft hyphen, lowercase), query cleaning, `trim` / `join` / `local_day`, and paths: a UTF-8
  string becomes a path only by `path_of` (back by `utf8_of`), files open by `open_file` / `open_archive` (wide on
  Windows) — never `fs::path(std::string)` or `.string().c_str()`. `core/src/lookup/`: `Core` — request → `Card` (one `Entry` per
  dictionary: line, articles parsed into senses and examples, `.rel` sections), `section()` (a section's page of words with
  meanings, 20 per page), language by the dictionaries (InkPeek's `LangId.source`). Cross-test: `tests/inkpeek_cases_test.cpp` runs InkPeek's `cases.tsv` (on the packs' entries only: `LEXIPEEK_MODELS` may hold own dictionaries).
  `Card::text` is looked up and stored (history, ☆, answers' key); `Card::title` is shown, translated and asked (a phrase as
  selected); a dashed word no dictionary knows is a phrase (`Library::dashed`). Cases: `lookup_cases_test` (InkPeek's `tests/lookup`).
- `core/src/ai/` (InkPeek's `ai/`; facade `lexipeek/ai.hpp`): providers (`providers()`: Anthropic Messages API,
  OpenAI-compatible `/chat/completions` + `/models`, CLI `claude -p` / `codex exec` as one shell command line),
  `prompts.inc` (InkPeek's `Ask` word for word, generated once from its `Ai.kt`: the answers' `version` is Java's
  `hashCode` of the original prompt — `ai_test` and `views_test` run InkPeek's `tests/versions`), least reasoning per host and its `recall`
  (settings.json `ai.recall`), errors as `Code` → `error_text` (InkPeek's AiErrors), `render` (a tab's light Markdown
  under the app's headings), `answer` (the store first: `ai.put` under the answer language's English name, as InkPeek).
  `Transport` (`ai/ai.hpp`): libcurl (`http::request`, any status) and the shell (`popen`), or `file_transport` for
  tests and snapshots. `Core::ask(card, Ask, key)` — only on the person's action; `Card::ai` says what the card offers
  (from `Settings::ai`, `AiSettings`: provider, models, url, commands, translate, prefetch, prompts, picked, recall);
  views: `CardTab::analysis/context`, `CardState` `by_ai` + `quick/analysis/context` (`AiState`), `card_asks` (what to
  ask now: the open one first, the others with prefetch), `with_answer`, row style `markdown`; Settings → AI rows
  (`text`, `secret`, `model` kinds, `edit` = a prompt id for ✎), `prompt_editor` / `settings_prompts`, dynamic
  Card → Opening choices. The key never reaches the core's settings: the shell passes it per call.
- Languages you learn (spec M7, InkPeek's milestone 21): settings.json `study` (per answer language, one (a list, for compatibility);
  `lexipeek/study.hpp`, `views/study.cpp`: InkPeek's `Study`), `Core::lookup` fills `Card::study` (`Learned`: the pack
  answer → X's entry index, translated words, a phrase's gloss, the method) only for a text in the answer language;
  `card_view` draws blocks, `CardState::learned` the translations (`Core::translate_into`, the session one after
  another); AI: `ai::study_prompt` + `version(a, s, study)` (InkPeek's `Ai.STUDY` word for word; its numbers: `tests/versions`);
  Settings row kind `checks` (`study.<code>` toggles). Empty list: the old paths.
- `core/src/anki/` (facade `lexipeek/anki.hpp`): the Anki binding through AnkiConnect v6 — `notes` (the store's saved words,
  phrases, history → notes, `key_of`), `Sent` (`<data>/anki.json`), `check`, `send` (note type `Peek` and decks made when
  missing, notes found by their Key field, then updated or added, by `multi`; an update without a reading at hand leaves Audio as it is), `Sender` (in `Core`: one thread looks at the
  store every 3 s (its notes made again only when the store — `Store::changes` — or the settings changed), asks Anki every 30 s, makes one missing reading at a time through `Reader` — the core's
  `Speaker::make_now`, the text's language by `source()` —, sends what waits — a note Anki refused again after 2 min; what it did in `<data>/anki.log`; started by the shell, never in snapshot mode).
  Views: Settings → Sync → Anki rows (`anki_rows`, picked by the tab's key; a text row's `choices` are Anki's decks to
  pick), `NotesRow::key` / `anki`. Tests: `anki_test`'s fake AnkiConnect on 127.0.0.1 and a fake `Reader`. AnkiConnect's
  key: Keychain account `anki` (Mac), Credential Manager's `anki` (Windows); `SettingsState::anki_app` (Anki runs) by the shell.
- `core/src/packs/`: `packs` (list, install, remove, levels, needs, `cannot` reasons; an update's folder replaced with every
  engine's files of the data dir closed — `Packs::closing`, `Core::without_files` — and its move tried for 2 s), `http` (libcurl: Range resume,
  progress, cancel; native CA store on macOS / Windows). Tests serve a fixture release by `file://` (no network).
- `core/src/mt/`: `text` (steps, Marian options, sentences, chunks — pure, tested), `model_host` (one model, idle
  thread), `bergamot`/`llm`/`langid` (the engines, as InkPeek's `*_jni.cpp`), `translator` (the methods).
- Sentences: `mt/sentences.cpp`, UAX #29 as ICU without suppressions; table `mt/sentence_break.inc` from
  `scripts/gen-sentence-break.py <SentenceBreakProperty.txt>` (Unicode 17); tests: `tests/data/SentenceBreakTest.txt`, InkPeek's cases.
- `core/src/speech/` (spec M9, facade `lexipeek/speech.hpp`): Read aloud by qwentts.cpp's C ABI (`qt_*`). It is its own
  shared library (`cmake/tts.cmake`: an ExternalProject of `engines/qwentts`, `libqwen.dylib` exporting only `qt_*`, its ggml
  fork static inside, its Metal ObjC class renamed) — never linked statically next to llama.cpp's ggml. `LEXIPEEK_TTS` on on
  macOS (the app embeds the dylib in Frameworks; `LexiPeek.entitlements` turns library validation off: a local or ad-hoc
  signature has no Team ID) and on Windows (`qwen.dll` beside each program), off on Linux; off, `built()` is false.
  `speech.cpp`: the model's pinned HF files and sha256, `max_tokens` (a reading's length by its text), `.rvq` packing (11 bits, 16 codebooks),
  WAV in (torchaudio's sinc resample to 24 kHz, as qwentts reads a reference: latents byte-identical to `qwen-codec --talker`)
  and out, voices: the app's (`core/src/speech/voices/<lang>-<female|male>.{spk,rvq,txt}`, embedded by CMake as
  `voices.inc`; sources in `voices/SOURCES.md`), own (`<data>/voices/<id>.*`), kept readings
  (`<data>/readings/<sha256>.wav`, newest 2,000; a saved note's own in `saved/<sha256 of the note>/`: `note_read`, `Speaker::keep` / `forget`). `engine.cpp`: `Speaker` (in `Core`): one worker, the newest reading wins
  (qt's cancel callback), the model in its own `ModelHost` with Settings → Read aloud's time (3 min), `GGML_BACKEND=CPU` for
  "On the GPU" off, seed 42. Views: `card_read` / `views/read.cpp` (▶ by context, ▶'s menu
  (word / word with the forms in its brackets: `read_menu`, ▶'s own + off the default `read_marked`,
  `CardSession::choose_read`, `app::pick_read`), rows' ▶,
  loading and error lines),
  `CardState::reading`, `CardSession::read / take_play / played / reading` (the shell plays the WAV: `Player.swift`).
  **The engine** (spec M11, `speech.natural`): the natural voice above, or the OS's own — then `read` makes no reading
  (no model, no file, no phases) and hands the shell the text, `take_say`, which that OS says; `said_failed` when it
  has no voice for the language. The system voices are the default; an install whose `<data>/tts/` is there keeps the
  natural one (`load_settings`). Files stay the natural voice's: a kept reading, ☆'s own, Anki's Audio (`make_now` →
  later). Shells: `Player.swift` (`AVSpeechSynthesizer`, the language's best voice), `os::speak` on Windows; the Qt
  shell has no ▶ at all.
- `core/src/store/`: InkPeek's one sync log format (`docs/formats.md` "Sync log", cases `tests/sync/{reader,identity,writer}`).
  `log` — pure: lines (canonical bytes, `raw` kept), HLC, device folders, read, append, `device.json`, `keep_id` (two
  installs with one id), merge (`id`, `origin`, `updated_by`, `devices`), `compact_folder`.
  `store` (`Store`, opened on a thread of its own — the launch goes on, every call waits for it): this device in `<data>/device.json` (id `mac|win|linux-<8 base32>`, name, created; none: a new id); own
  lines always to `<data>/inkpeek-log/<id>/<YYYY-MM>.jsonl` first (the whole own log stays local), then to
  `<sync>/inkpeek-log/<id>/` (settings.json `sync`) at once by the store's own thread once the folder was checked
  (`push_files`): month files made equal (append, or whole after compaction), `device.json`. The folder's files are read
  and written only outside the store's lock (`sync_m`, one sync at a time): a stalled share never holds a look-up, ☆ or
  Notes. `sync(force)` (launch: forced, each shell on its sync thread; the shells' timer, not forced: only when the folder's files
  changed or own lines wait): the two-installs check once per folder (keep when the folder's newest own lines are lines
  of the local own log, else a new id, the same name, and the own lines the folder lacks written again as the new id's),
  again before every push (a failing one pushes nothing and checks at the next sync: two installs running at once), push, other devices' folders mirrored into `<data>/sync-cache/`
  (read while the folder is away or after it is dropped; a device folder that cannot be read keeps its copy), the view
  rebuilt from data + cache (never the folder itself; read and merged outside the store's lock, swapped in under it with
  own lines written meanwhile); → whether the view changed. `set_folder`:
  another folder, read at once. No sync folder: the data dir only. The local log before the sync format
  (`<data>/log/*.jsonl`, `"v":1` lines): imported once at open (`import_old`) as this device's own lines with their
  times, the folder then renamed `log.imported`; a line already there is never written twice.
  `<data>/lexipeek.db` is a view: rebuilt from the logs on open and `sync()`, a text's rows re-merged from its lines on
  each write; the 1,000-entry limit only in the view. Backup (`Store::backup` / `restore` / `daily_backup`): the view as
  InkPeek's backup file; an import writes own log lines (`Line::t` kept for texts the logs do not know). Compaction: the
  own folder on open, when it has ≥ 1,000 lines and ≥ 2× what it keeps (kept lines byte-equal, in their month files).
  `store::fixed_now` fixes the wall clock in tests. Views: the Settings section Sync (`SettingsSection::sync`, its tabs
  by key: `sync` — `sync_rows`: what syncs, the folder, one status line and this device from `SettingsState::sync` = `Engine::sync_info`,
  the hint, the backups (Export… / Import…: the shells, Mac / WinUI / Qt);
  other tabs join it), help topic Sync.
- Marian's headers do not compile as C++20 (`std::result_of`): `bergamot.cpp` is its own C++17 target.
- Bergamot's `BlockingService` is never destroyed: at exit it would outlive marian's statics and abort.
- Marian needs BLAS and LAPACK: Accelerate on macOS, OpenBLAS + clapack (vcpkg, no Fortran) elsewhere. Windows: static CRT (`/MT`, Bergamot's
  choice) everywhere, triplet `x64-windows-static`; macOS: overlay triplets in `cmake/triplets/` (macOS 14).
- llama.cpp on the GPU: Metal on macOS, Vulkan on Windows (vcpkg's headers and glslc; the system's `vulkan-1.dll`
  delay-loaded, `cmake/vulkan_win.cpp`: without it the CPU). Software devices (lavapipe) are skipped unless
  `GGML_VK_VISIBLE_DEVICES` names them; `lexipeek-cli gpu` lists what it sees, `LEXIPEEK_LLM_LOG=1` keeps llama's log.
  With a GPU the AI model's processor needs do not apply (`Device::gpu`, `cannot`).
- Engines build as C++17 (`cmake/engines.cmake`), our code as C++20. Linux: OpenBLAS `dynamic-arch` (a cached
  build runs on other runners' CPUs, else SIGILL), marian's `USE_STATIC_LIBS` off (glibc's `libm.a`).
- CI (`.github/workflows/ci.yml`, map in `docs/testing.md`): macOS arm64, Linux x64, Windows x64 on every push; Linux ASan + UBSan
  and the Qt shell on Windows only in a run by hand; vcpkg's binaries cached under the hash of their ABIs;
  the compiler's output by sccache (main keeps one cache per job);
  packs from the release (cached): models and six dictionaries on macOS and Linux, dictionaries only on Windows (InkPeek's
  device cases). Windows: MSVC's environment (`ilammy/msvc-dev-cmd`), the core by Ninja with `-DLEXIPEEK_QT=OFF` into
  `build`, then `scripts\build-win.cmd build` (the WinUI shell over that dir, NuGet packages cached; the folder as the
  `LexiPeek-Windows` artifact); jobs by hand: `linux-asan`, `windows-qt`. The shells' snapshots and checks are local
  only. A new runner image (its compiler) builds vcpkg's ports once, then its own cache key holds them.
- `mac/`: `cmake/apple_bundle.cmake` walks `lexipeek_core`'s link closure and `libtool`s it into
  `build/mac/liblexipeek_all.a` + `link.xcconfig` (frameworks, system libs); Swift imports the facade through
  `mac/Bridge` (module `LexiPeekCore`): only typedefs for template instances and `std::optional` readers — no logic.
  The card (`CardView`, `CardModel`) draws `lexipeek::card_view`; its state is the core's `CardState`. A clicked word
  (row `link`) opens in the same card; the core's `CardNav` (`views/nav.cpp`) keeps the cards before it and decides
  every step ("←", sections, methods, the badge's re-lookup) as a `CardStep`; `app::CardSession` (`lexipeek/session.hpp`,
  `views/session.cpp`) carries the steps out for every shell — look-ups and sections on one queue, translations on another
  (one at a time for the process), AI answers at once, a newer request wins, a card's ← stops only its own translation by
  tag — and the shell polls it from its UI thread while `busy()` (Swift takes no callbacks). The line beside the icon at the
  selection (spec M12): `Core::peek` decides it with the card's own `first_state` / `card_asks` (offline translation or
  AI's; a word's line, with Grammar in the line, starts with `card_view`'s title; `Source::peek` writes nothing; the last peek's translation and AI answer — a shared future, done or on its way —
  are what its card's `translate()` / `ask()` give) carried out by `app::Peeker` (the shell's AI key, as the card's) on
  the same two queues and an AI thread, polled by each shell's `SelectionIcon`.
  ☆: `Card`'s `save_text`/`save_kind`/`save_line` (InkPeek's `saveKey`, set in `lookup`), `Core::toggle_saved`.
  The LexiPeek window (`MainWindow.swift`, menu bar → Open LexiPeek): Look up (an embedded `CardView`, its own
  `CardModel`) and Notes (`NotesPane.swift` draws `notes_view`, reloads on `.notesChanged` posted by the card). Each
  `CardModel` has its own `CardSession`: the window's and the pop-up's requests never cancel each other. `NSApp.mainMenu` (App, Edit, Window) gives text fields ⌘C / ⌘V / ⌘A / ⌘Z.
  Settings (`SettingsView.swift`): toolbar sections, a segmented control of sub-tabs, `RowsView` draws the core's rows;
  a change goes `app::toggle` / `choose` → settings.json, then `Prefs.reload()` (its `changed` → `configure`) and
  `L.apply()` (`app::set_language`: the app's language — the setting, else the system's when it is one of the eight, else
  English; a new install's settings.json gets it as the answer language too), then the window's labels again.
  Hotkeys and app lists stay `Prefs` bindings (platform values); `OtherDictionariesPane.swift` is own dictionaries' pane (with the dictionary order; Article's "Dictionary order" opens it). The card's keys: `LexiPeekKit`'s
  `CardKeys` — only Esc and ⌘P are hotkeys (while it is open and not pinned); ⌘S, ⌘., ←/→, Delete / ⌘[ are local, while
  the card has the focus (a hotkey takes the key from every app). Dock: `front(window)` makes the app regular, the last
  titled window's close (`Dock.regular`) an accessory again.
  AI: `Keychain.swift` (one generic password per provider, service `dev.kafeg.lexipeek.ai`; never read in snapshot
  mode — a Keychain prompt would show on the screen), `CardModel.askAI()` sends `card_asks` on the `CoreClient`'s
  concurrent AI queue (after a look-up, a tab picked, AI translation picked, "←"); Settings → AI in `SettingsView.swift`
  (`LineField`, `KeyField`, `PromptSheet`, `ModelSheet`). An ad-hoc signed build may make the Keychain ask once
  for the key after a rebuild (`SIGN=<identity>` keeps it).
  The first-run window (`FirstRun.swift`) draws `app::first_run`; its state is the core's `FirstRunState` (`first_run` in settings.json).
  `Downloader.swift`: every download through the core (`app::Download` polled) and `[String].cxx`.
  `LexiPeekKit` — pure Swift (shortcuts, placement, the card's keys, Dock), tested without the core (`make app-test`, CI's macOS job); hotkey labels, `lexipeek://` links, menu lines and the backup's file name come from the core (`app::hotkey_label`, `link`, `menu_line`, `backup_file`). `CoreClient` — the
  engine and queues for the rest (Notes, settings, packs; the sync folder's own queue: at launch `name_device` (the
  computer's name) and `sync(true)` (`prepare` on the indexing queue meanwhile), then `sync(false)` every 30 s, `.notesChanged` on a change).
  Settings → Sync: `SettingsModel.chooseSyncFolder` (NSOpenPanel → `set_sync_folder`), the status line and this device
  from `sync_info`, Export… / Import… (`backup` / `restore`; what they said: `SettingsState::backup_said`) — Notes has none.
- `qt/` (M6, the Linux app (M10) and Windows' fallback; macOS only to work on it): Qt Widgets on qtbase alone (vcpkg feature `qt`, `-DLEXIPEEK_QT=ON`, off
  by default — on Windows too since M8: `build-win.cmd <dir> qt`; static on Windows, host triplet = target). It draws the same `views` as `mac/`: `card` (CardModel
  polls its CardSession, CardWidget draws CardView), `popup` (the pop-up card), `main_window`, `settings_window` (+
  `packs_pane`, `dicts_pane`), `first_run`, `shell` (tray, menu, hotkeys), `core_client` (pools; `run(pool, work,
  done, ctx)` drops `done` when ctx is gone), `ui` (shared small widgets; `clear` deletes later: a redraw may come
  from a widget's own signal), `fluent` (the Windows 11 look: palettes, one style sheet, the system's icon glyphs drawn
  by GDI, toggle, settings card, tabs). OS parts only in `platform.hpp`: thin Qt adapters (QRect, QStringList, QWidget)
  over the shared layer below.
  Texts: the core's, with `set_ui_platform("windows")` (a key's `@win` text replaces it; Linux: `"linux"`, its `@linux`
  text, else `@win`). Linux: `scripts/build-linux.sh [dir]` (vcpkg's static Qt with its xcb platform, `QT_QPA_PLATFORM=xcb`
  forced: XWayland on Wayland; libstdc++ static, `lib/` (xcb's helper libraries) by DT_RPATH `$ORIGIN/lib`) → `dist/LexiPeek-Linux-x64.tar.gz`;
  `.github/workflows/linux.yml` (Ubuntu 22.04 + GCC 13: release.yml calls it with the tag; by hand, its dry run; a push to main touching qt/, platform/, core/include/ or the build) builds it and runs `--self-test` under Xvfb.
  GCC 13 comes from ppa:ubuntu-toolchain-r/test, which answers 503 in bursts: ask apt for `'^g\+\+-13$'`, never `g++-13`
  — a name apt cannot find and whose `+` makes a pattern is matched as one, so it installs llvm and rust headers in its
  place and still exits 0 (`add-apt-repository` and `apt-get update` only warn on a 503, and `apt-cache policy` reads
  the same pattern). The compilers answer for themselves after the install; a failed build prints vcpkg's own logs,
  which the job's log otherwise only names. **UI check:
  `scripts/qt-snapshots.sh`** (`build-qt/snapshots/index.html`; `lexipeek-qt --snapshots <dir>` on Qt's `minimal`
  platform with fonts: nothing on the screen; the Mac app's cases from `scripts/snapshot-cases.sh`) — look at every image.
  Windows' real look and the OS parts need a signed-in desktop (over SSH: the classic theme, no hotkeys, no Credential
  Manager): `scripts/win-e2e.ps1` there (self-test, a selection in Notepad, hotkeys, Esc, typing, a link, a second
  launch, screenshots), `scripts/win-apps.ps1` (the hotkey in other apps: browsers, editors); `LexiPeek.exe --probe-selection <file>` says what UI Automation, and the window messages, see at the focus. Selection:
  UI Automation's TextPattern, else the classic Edit messages at the focused control — a Win32 Edit/RichEdit (Notepad)
  and Scintilla (Notepad++), whose offsets count the document's bytes, not UTF-16 units; never the clipboard. An app
  that gives neither (SumatraPDF, Opera 12 Presto) has no honest way left: its card is the one with a field to type in
  (`docs/windows-selection.md`).
  Mac: a web view's selection by its text markers, paragraph by paragraph (Chromium / Electron give none between
  blocks); `<data>/ax-probe` makes the lookup hotkey write what each AX way gives into `<data>/ax-probe.txt`.
- `platform/` (`lexipeek_platform`, `lexipeek/os.hpp`, namespace `lexipeek::os`): the Windows OS parts for both shells, no
  UI toolkit in its interface (UTF-8 strings, physical pixels, `void *` window handles): hotkeys (RegisterHotKey to a hidden
  window: WM_HOTKEY and WM_COPYDATA come through any message loop), the selection (UI Automation, else EM_GETSEL), Credential
  Manager, the Run key, one instance per user (`hand_over` / `receive`: the hidden window titled "LexiPeek receiver", the same
  wire as before; the sender's window in wParam: refused unless this session, this user, medium integrity or more; dwData 1,
  ≤ 1 MB, strict UTF-8; the message filter opened only when running elevated), the per-user install (`install(version, folder)`: the WinUI build copies its folder, Qt its exe),
  `lexipeek://`, CLI providers, low memory, glyph masks, the system voice (`speak` / `speaking` / `stop_speaking`:
  SAPI 5 says it, the shell polls it to its end), `self_test` (the OS checks of both shells' `--self-test`).
  Linux (`linux/`, only with `LEXIPEEK_QT`: QtCore's loop, QtDBus, Xlib): hotkeys by `XGrabKey` on the root (ids from 100:
  the card's keys), on Wayland ids below 100 through the GlobalShortcuts portal (`Portal`, moc'd), none there →
  `desktop_shortcuts()` names the program for `--lookup-selection` / `--input`; the PRIMARY selection by its own X
  connection (UTF8_STRING, INCR; never CLIPBOARD), else `wl-paste --primary`; a socket in `$XDG_RUNTIME_DIR` (same uid);
  autostart and the desktop file `dev.kafeg.lexipeek.desktop` (Exec = where the program is now, `lexipeek://` in
  mimeapps.list); keys by libsecret (dlopen), else `~/.config/LexiPeek/keys.json` 0600. `none.cpp` elsewhere.
- `win/` (M8): WinUI 3, unpackaged and self-contained, `/MT` like the core; `scripts\build-win.cmd [dir]` (CMake core and
  platform → `<dir>/win/lexipeek-core.props` + `version.h` by `cmake/win_shell.cmake` (link closure: `cmake/link_closure.cmake`,
  shared with mac) → NuGet `win/packages.config` → MSBuild → what ships trimmed into `<dir>\win\LexiPeek\`);
  `build-win.cmd [dir] qt` builds the Qt shell instead. Hotkeys: a taken default gives way to `hotkey_choices`' next
  (Win+Shift+E / Q, saved); one still taken: a tray notification (`Tray::notify`, a click opens Settings → Hotkeys). The vcxproj runs the XAML passes itself (Build Tools have no
  WindowsXaml targets; a full VS, as CI's, does not import them here); its toolset is the installed VS's default. `App.xaml.cpp` — the process (qt/main.cpp's: arguments, one instance, install question, every
  way out through `app::leave`), `shell` (tray, its menu, hotkeys, the selection read), `tray` (Shell_NotifyIcon), `MenuHost`
  (the tray menu: a `MenuFlyout` from a 1-pixel host window at the click), `ui` (texts via `tr`, Mica windows with the content in
  the title bar, `ask`), small screens as XAML text (`load` + `part`), `card` (`CardModel` polls its `CardSession`, `CardWidget` draws `CardView`:
  tabs in a `SelectorBar`, rows as `TextBlock`s of runs and hyperlinks — the core's `markdown_spans` / `html_spans` —, the
  bottom row's icon buttons and `DropDownButton`s; `embedded` for the LexiPeek window), `popup` (the pop-up card: a framed
  window without a title bar — DWM's corners and shadow —, `WS_EX_NOACTIVATE` unless typing, acrylic kept active, Esc and
  Ctrl+P as hotkeys only while open and not pinned, an outside click by polling the mouse, a drag on its background),
  `selection_icon` (`os::watch_input`; a context menu's frame, subclassed: XAML windows have a minimum size). A window's slot is let go in
  its Closed handler: close a copy (`auto w = slot; w.Close()`), never the slot itself (use after free at exit). Needs a
  signed-in desktop (over SSH it fails at start); `--self-test <file>` (OS checks), `--snapshots <dir> [--cases <file>]
  [--ai-fixtures <dir>]` (RenderTargetBitmap of each case, light and dark: XAML's own rendering; the card cases of
  `scripts/snapshot-cases.sh` as `<name>-light|dark[-end].png`, what failed in `failed.txt`; screen captures of WinUI windows can be blank on a VM's basic display
  adapter), `scripts/win-e2e.ps1 -Exe <dir>\win\LexiPeek\LexiPeek.exe` (and `scripts/win-read-e2e.ps1`: Read aloud).
  The LexiPeek window: `MainWindow.xaml*` (its pages in the XAML, drawn by code); made again after each close, so what
  outlives it — the card's `CardModel` and the query — is the shell's `MainKeep` (a `CardModel`'s listeners and a
  `CardWidget` forget each other when the widget goes).
  Settings and About: `settings_window` (+ `packs_pane`, `dicts_pane` with the catalog window, `settings_ui`: setting cards,
  dialogs, pickers) draw the core's rows (Settings → Sync: `pick_folder`; the sync folder's calls on
  `CoreClient::syncing`, its 30 s timer there too); made once, their X hides them (downloads go on), a close by code makes them again.
  `first_run` (qt/first_run's steps as Windows' setup pages: no Accessibility step) is made once too; Done or its X finish it.
  Its snapshots: `firstrun?step=…` lines (`snapshot-cases.sh`'s `firstrun_cases` without `access` / `done-later`) on an empty
  data dir with `--firstrun-from <a data dir>` (its packs.json / installed.json copied in as the step needs).
- Icons: `mac/Icon/AppIcon.svg` (the card at the cursor) and `MenuBarIcon.svg` (a template glyph) → `scripts/gen-icons.sh`
  (rsvg-convert) → `Assets.xcassets` and `qt/icons` (PNGs and .ico committed; the tray's glyph white and black from `MenuBarIcon.svg`; `win/LexiPeek.rc` takes the .ico files). An old icon after a rebuild is LaunchServices' cache: `lsregister -f`.
- A Debug `LexiPeek.app` would also claim `lexipeek://`: the test scheme builds only `LexiPeekKit`.
- Warnings as errors only for our targets (`lexipeek_flags`); engines are `SYSTEM` and keep their flags.

## Release
`scripts/release.sh [--pre] [--no-linux]` (the owlproj skill project-release around it): `CHANGELOG.md` needs a `## <VERSION>` section
(the Makefile's `VERSION`), the script dates it, tags `v<VERSION>.<commits>`, waits for `.github/workflows/release.yml`
(macOS zip ad-hoc signed, `LexiPeek-Windows-Setup.exe` — that folder in an Inno Setup installer, `win/LexiPeek.iss`
(per-user, into os::install's folder, LexiPeek started at the end; CI's Windows job builds it as 0.0.0) —,
`LexiPeek-Windows.zip` — the WinUI shell's folder with the notices —, `LexiPeek-Linux-x64.tar.gz` — linux.yml's; publish waits for that job but runs whatever it ended as (`if: always()`), so a broken Linux runner holds back nothing: then the release has no tar.gz and the script wants `--no-linux` —, notices, SHA256SUMS; the workflow refuses a tag that is not the commit's
version) and checks the published files; run it again after a failure. A new minor version: `VERSION` in the Makefile
(`cmake/version.cmake` reads it) and `qt/lexipeek.rc.in`, a new CHANGELOG section. `THIRD_PARTY_NOTICES.txt` (in each
download) again after a port or engine changes: `scripts/gen-notices.sh` with each build's vcpkg `share/` (`--mac`,
`--win`, `--linux`) and `--xcb` (a Debian/Ubuntu `/usr/share/doc`, for `lib/`'s licenses).

## Rules
- Branch model: `main` only, commit and push to `main`.
- Spec first: a new feature → `docs/spec.md` → implement by milestone, stop after each.
- **InkPeek is the reference.** No shared code. Behaviour and data formats (`packs.json`, sync log, records) are
  defined in InkPeek first; LexiPeek matches them. `tests/inkpeek` (submodule, pinned) gives the cross-test data;
  moving its pin = catching up: bump, run tests, fix LexiPeek. Never change a case to make LexiPeek pass.
- **No AI in core.** Look-up, header and translation work offline from the packs. AI is an optional tab, only on
  the person's action. No guessing heuristics in data.
- **An app, not a machine.** Everything comes from the app's own downloads (InkPeek's `packs` release, sha256).
- **Logic lives in the core**, tested there; a shell only draws `views` and calls the facade. `core/` never
  includes UI or OS headers; strings are UTF-8, normalised with utf8proc (NFC, lowercase), regex only PCRE2, sentences by our UAX #29 segmenter. KISS; comments — one line at most.
- The API key never goes to logs, UI or commits.
- **Nothing of the author's infrastructure** in the repo: no host or VM names, IPs, runner labels, paths. Build
  scripts and CI are generic (GitHub-hosted runners); building on private machines is documented outside this repo.
