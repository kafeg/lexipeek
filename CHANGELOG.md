# Changelog

## 0.2 — 2026-11-02
### 0.2.432 — 2026-12-30
- Turkish: InkPeek's new language packs Turkish → Russian and Turkish → English are in Settings → Languages → Packs
  (a dictionary that knows a word's forms, offline translation through English, AI translation by Hy-MT2).
- Turkish words with a capital İ or I at the start of a sentence are found: "İyi" opens iyi, "Ilık" ılık.
### 0.2.430 — 2026-12-10
- Beside the icon can show a word's grammar before its translation, as its card's header has it: "das Haus (Hauses,
  pl. Häuser) — дом"; a form names itself, then its base form ("Häusern: das Haus (Hauses, pl. Häuser) — дом").
  Settings → Card → Opening → Grammar in the line, off by default. A long header gives up its forms first ("fand:
  finden (…) — находить"), so the translation always shows.
- The icon at the selection waits for a slow translation: while its line says "…" it stays (a large model on a slower
  computer, or AI on a slow network, used to answer after the icon was gone); its 8 seconds start when the line arrives.
- Windows: the icon at the selection and its line follow Settings → Appearance (dark or light), as the card does.
- German: "seinem", "ihrem", "unserem" read as the possessive (sein: his), not the verb sein, with the language packs'
  newest version (Settings → Languages → Packs → Update).

### 0.2.425 — 2026-12-10
- The icon at the selection can show a translation right beside it, so a glance gives the meaning without opening the
  card (Settings → Card → Opening → Beside the icon; off by default). "A word's translation": a selected word gets its
  first translation from the dictionaries. "Words and phrases": a selected phrase or sentence also gets the translation
  its card opens on, a moment later (a "…" while it runs): the offline one by the method last picked in a card, or, with
  Card → Opening on the AI translation, the AI's — then every selected phrase is one AI request. The word choice never
  loads a model or asks AI. A click on the icon or its line opens the card with that translation already there, never
  translated or asked twice. Nothing of it goes into History. On macOS and Windows (Linux has no icon at the selection).
- AI: Google's Gemini through an OpenAI-compatible address works with models that cannot turn thinking off: its
  error names no setting, so LexiPeek now asks again without the reasoning setting and then without JSON mode, as it
  does for other servers. Gemini's own error messages (a wrong key, say) are shown as it wrote them.
- German nouns read right inside a sentence. Word by word, "aus unruhigen Träumen" reads Träumen as der Traum, not
  the verb träumen (also Antworten, Fragen and about a thousand other noun forms). A word's card opens such a form's
  noun first: "Wegen" shows der Weg, then the word wegen on a line of its own, as "Morgen" shows der Morgen, then
  morgen. Dictionaries from FreeDict+WikDict show a word's translation, not its definition glued to it ("zum — to the").
  Dictionary indexes are built again once, at the first look-up. "ist", "einen" and "zum" read as sein, ein and zu with
  the language packs' newest version (Settings → Languages → Packs → Update).
### 0.2.417 — 2026-11-26
- Read aloud: the computer's own voices, beside the natural one. Settings → Read aloud → Read with picks which of the
  two ▶ uses. A system voice speaks the moment ▶ is pressed — no model to download, nothing kept on disk, every
  language the computer has a voice for; the natural voice reads as a person would, as before. An install that already
  downloaded the natural voice's model keeps it picked, so nothing changes until you pick the other one. What a saved
  word keeps, and a note's audio for Anki, stay the natural voice's: a system voice is said and gone, not kept as a
  file, so notes go without audio while the system voices read.
### 0.2.414 — 2026-11-23
- Linux x64: `LexiPeek-Linux-x64.tar.gz` is back. The release before this one went out without it, its build having
  stopped on a package mirror. The app itself is the one of 0.2.407, unchanged: on macOS and Windows there is nothing
  new here.
### 0.2.407 — 2026-11-23
- Read aloud: a word whose headword carries forms in brackets ("das Haus (Hauses, pl. Häuser)") can be read with them —
  "das Haus, Hauses, Häuser" —, not only as the word. A small menu by ▶ picks which of the two it reads; the choice is
  kept for the next cards, and ▶ carries a small + while it reads the forms. The grammar inside the brackets ("pl.") is
  never read. What a saved word keeps, and Anki's audio with it, is the word itself as before.
- Windows: the selected text is read in Notepad++ and other editors built on Scintilla. SumatraPDF and Opera 12 give
  no selection to any other program: there the card opens with a field to type in.
- Settings → Card → Appearance no longer says that the card's font syncs between computers (no setting does), and a
  font the computer does not have is named as one to install.
### 0.2.397 — 2026-11-11
- The card's font can be any font installed on the computer (Settings → Card → Appearance → Font), besides System, Serif, Rounded and Monospaced.
### 0.2.395 — 2026-11-10
- AI translation picked in the card's method menu is kept for the next cards (Settings → Card → Opening), as an offline method picked there already was; picking an offline method brings it back.
- Windows: packs download behind a firewall or proxy that blocks certificate revocation servers (the error "CRYPT_E_REVOCATION_OFFLINE"); revocation is still checked where those servers answer.
### 0.2.390 — 2026-11-04
- Offline translation uses less memory: each loaded model by about its file size (≈ 30 MB for a language pair).
### 0.2.388 — 2026-11-04
- Words joined by a dash with no spaces ("you—resentful", "Haus—Garten") open word by word when no dictionary knows the
  whole; a real entry ("well-known", "E-Mail") still opens as a word, also with another dash ("well—known"), and a
  hyphenated word no dictionary knows shows its parts in the word list.
- A phrase's title, translation and AI keep it as selected, quotes included ("привет" - сказала она); a word loses a
  pair of quotes or brackets together.

### 0.2.386 — 2026-11-03
- The icon at a selection is on for a new install (Mac and Windows): select text with the mouse, click the icon, the
  card opens. Settings → Card → Opening turns it off.

### 0.2.385 — 2026-11-02
- Linux x64: `LexiPeek-Linux-x64.tar.gz` (glibc 2.35+: Ubuntu 22.04, Debian 12, Fedora 36 or later; X11, or Wayland
  through XWayland). Unpack and run `LexiPeek/lexipeek`: Ctrl+Alt+D looks up the primary selection — the text you
  selected, never the clipboard —, Ctrl+Alt+A opens a card to type in; the tray, the app menu and `lexipeek://`,
  Open at login, keys in the desktop's keyring (else a file only you can read), Notes, sync with InkPeek and Anki
  as on the other two. On Wayland without global shortcuts: bind `lexipeek --lookup-selection` in the keyboard settings.
  Read aloud and the icon at the selection are not on Linux yet.
- Windows: `LexiPeek-Windows-Setup.exe`, an installer — for you, no administrator rights, the Start menu, removed in
  Settings → Apps —, and LexiPeek starts when it is done, with its first run. The zip stays, to run from its folder.
- The first run lists what it downloads before it starts: each file, its size and where it comes from.
- Windows: when another app has taken Win+Shift+D (or Win+Shift+A), LexiPeek takes Win+Shift+E (Win+Shift+Q); when
  that one is taken too, a notification says so and opens Settings → Hotkeys.
- Windows: the card opened for the first time after the start is whole again (its bottom cut through the text field).
- Windows: About and Settings opened from the LexiPeek window come to the front (they opened behind it).
- Windows: the icon at a new selection shows LexiPeek's glyph, as the tray and the Mac's icon do (it showed the app's
  icon). It stays off by default, as on the Mac (Card → Opening).
- As InkPeek: a dictionary whose entries end in a sound or a picture shows their text; a word written with a separate
  umlaut mark (a + ¨, as some readers copy it) is found; a long text's AI answer is not cut short any more (its limit
  grows with the text) and says so when it is cut; AI answers about a language you learn open in InkPeek and back through sync.

### 0.2.376 — 2026-11-02
- Windows: LexiPeek names its version right (0.2.366 said 0.1.366 in About and its install, and Check now offered
  0.2.366 to itself).

### 0.2.366 — 2026-11-02
The first release: macOS 14+ (Apple Silicon) and Windows 10 (version 1903 or later) or 11, x64. Linux is not in this
release. 0.1.351 was a pre-release of it.
- Select text in any app and press ⌥D (Win+Shift+D on Windows): a card at the selection with the dictionary entry,
  its grammar and the base form of an inflected word, a phrase word by word, and an offline translation. ⌥A
  (Win+Shift+A): a card to type in.
- The card draws a thin line between separate results — each dictionary, each word of a phrase, each section — as
  InkPeek does.
- InkPeek's language packs: dictionaries with grammar from Wiktionary, Mozilla, OPUS-MT and Hy-MT2 translation, all on
  the computer; the AI model on the GPU (Metal on a Mac, Vulkan on Windows) when there is one.
- Own StarDict dictionaries and folders, and a catalog of free ones.
- The language you learn: text already in your own language opens in it — its dictionary lines with each word's own
  grammar and frequency, and its translation.
- Read aloud: a word or a sentence in a natural voice (female or male), made on the computer; your own voice from a
  short recording.
- Optional AI with your own key or a local server: AI translation, Analysis, Context.
- Notes: ☆ words and phrases, History, backup and restore; synced with InkPeek through a folder, and into Anki by
  themselves through AnkiConnect, each note with its reading (Settings → Sync).
- The interface in English, Russian, German, French, Spanish, Italian, Portuguese and Polish.

Since the pre-release 0.1.351:
- "Keep the model in memory" sits next to the model it keeps: the translation model's in Settings → Languages →
  Translation, the voice model's in Settings → Read aloud.
- A long selection's card opens in under a second (a very long one took up to a minute); the menu-bar icon appears at
  once at launch; Notes and look-ups no longer wait while another device's notes are read; Anki's notes are prepared
  only when something changed.
- Windows: a pack update no longer fails with "Cannot move" while LexiPeek runs; two AI requests through a command-line
  provider no longer hold each other up; messages from other programs are checked; a Windows older than 10 version 1903
  gets a clear message at start.
