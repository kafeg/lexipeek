// One JSON for the app and the CLI: <data>/settings.json. Unknown fields are kept as they are.
#pragma once
#include <filesystem>
#include <functional>
#include <map>
#include <optional>
#include <string>
#include <vector>
#include "lexipeek/mt.hpp"

namespace lexipeek {

// The default is ⌥D / ⌥A; on Windows (ui_platform) Win+Shift+D / Win+Shift+A (default_hotkey).
struct Hotkey {
  std::string key = "D";  // a letter or a digit
  bool option = true, command = false, control = false, shift = false;
  bool operator==(const Hotkey &) const = default;
};

// Other (own) dictionaries, as InkPeek's Prefs: their order with the packs', which are off, folders read in place.
struct DictSettings {
  std::vector<std::string> order;        // dictionary ids, packs and others together (Card → Article)
  std::vector<std::string> off;          // own dictionaries switched off
  std::vector<std::string> folders;      // folders added by the person (KOReader's, GoldenDict's), read in place
  std::vector<std::string> sources_off;  // catalog sources not listed
  std::vector<std::string> got;          // "<url>\t<name>\t…": what a catalog download brought (its ✓)
};

// The card's settings (InkPeek's Card section): Opening, Article, Appearance.
struct CardPrefs {
  std::string phrase_open = "offline";  // a phrase opens on: "offline" (Translate) or "dict" (word by word)
  bool full = false;                    // a word's dictionaries as full entries, not short lines
  bool grammar = true;                  // the header's grammar from the packs: "das Haus (Hauses, pl. Häuser)"
  std::vector<std::string> sections{"rel", "syn", "expr", "forms"};  // .rel sections shown (InkPeek: origin off)
  int width = 400;      // points (a passage: 60 more)
  int text = 13;        // points
  std::string font;     // "" the system's, "serif", "rounded", "mono", or an installed family
  int height = 45;      // % of the screen at most
  bool history = true;  // what is opened goes to History (InkPeek's Card → Opening → History); off: nothing is written
  bool read = false;    // Read aloud is on (Settings → Read aloud, not kept here): the card's ▶
  bool read_forms = false;  // ▶ reads a word with the forms in its brackets (speech.forms): a new card starts on it
  bool read_natural = false;  // the engine (speech.natural): off, the shell has the OS say the text (no reading is made)
};

// The optional AI layer (InkPeek's AI → Connection · Modules). The API key is never here: the shell keeps it (Keychain).
struct AiSettings {
  std::string provider;                         // "" off, "anthropic", "openai", "openrouter", "custom", "claude-cli", "codex-cli"
  std::map<std::string, std::string> models;    // per provider; none: its default
  std::string url;                              // the OpenAI-compatible server's address
  std::map<std::string, std::string> commands;  // a CLI provider's program; none: "claude", "codex"
  bool translate = true;                        // AI translation as a Translate method
  bool prefetch = true;                         // opening one AI tab asks the others too
  std::map<std::string, std::string> prompts;   // edited prompt parts: "system", "analysis.grammar"
  std::map<std::string, bool> picked;           // answer keys switched from their default: "analysis.related"
  std::map<std::string, int> recall;            // which least-reasoning variant a (host, model) accepts
};

// Read aloud (M9): Qwen3-TTS Base 1.7B in a native speaker's voice per language.
struct SpeechSettings {
  bool on = false;
  // The engine (M11): the natural voice, which makes a reading with the model; off, the OS says the text itself — at
  // once, in every language it has, nothing downloaded and nothing kept.
  bool natural = false;
  bool male = false;  // the voices in the app: female or male, for every language
  bool gpu = true;    // Metal / Vulkan; off: the CPU
  int keep = 3;       // minutes the model stays after a reading (its own: it holds ~3.5 GB and is used now and then), 0: until quit
  std::vector<std::string> off;  // voices from a recording not used (ids)
  // ▶ reads a word's headword with the forms in its brackets ("das Haus, Hauses, Häuser"), not the headword alone:
  // the last choice of the card's ▶ menu, which is the only place that sets it (app::save keeps it).
  bool forms = false;
};

// Anki through its add-on AnkiConnect: saved words, phrases and (when on) the history go to their decks while Anki runs,
// each with its reading. "Peek": InkPeek shares the binding (the note type, its Key field). AnkiConnect's key is not here.
struct AnkiSettings {
  bool on = false;
  std::string url = "http://127.0.0.1:8765";
  std::string words = "Peek::Words", phrases = "Peek::Phrases", history = "Peek::History";  // decks
  bool words_on = true, phrases_on = true, history_on = false;
  bool sync = false;  // Anki syncs with AnkiWeb after a send
};

struct Settings {
  std::string answer = "ru";     // the answer language
  std::optional<Method> method = Method::direct;  // OPUS-MT (desktop: memory allows it); none: the first available
  bool mt_off = false;           // no offline translation: dictionaries only, Translate is AI only (InkPeek's "off")
  Hotkey lookup{"D"}, input{"A"};
  bool open_at_login = false;
  bool selection_icon = true;  // a small icon next to a new selection opens the card
  std::string selection_peek;  // beside the icon (spec M12): "" nothing, "words" a word's translation, "phrases" also a phrase's
  bool selection_peek_grammar = false;  // a word's line starts with its card's header: "das Haus (Hauses, pl. Häuser) — дом"
  bool pin_moved = false;       // a dragged card stays open, as pinned
  bool mt_english = false;      // Mozilla's English in between, under a translation through English
  bool first_run = false;       // the first-run window was finished once
  int keep_model = 5;           // minutes a model stays in memory after a use, 0: until quit
  std::vector<std::string> ignore_apps;  // bundle ids where the hotkey does nothing
  DictSettings dicts;
  CardPrefs card;
  std::string ui_lang;                  // the app's language, "" = the system's
  std::string theme;                    // "" as the system, "light", "dark": the card and every window
  AiSettings ai;
  std::map<std::string, std::vector<std::string>> study;  // languages you learn per answer language: "ru" → de, en (two at most)
  SpeechSettings speech;
  std::string sync;  // the sync folder (UTF-8), "" = none: Settings → Sync
  AnkiSettings anki;
};

// Missing or broken file: the defaults.
// This OS's default hotkey (look-up or input), then the ones to try in turn when h is taken by another app.
Hotkey default_hotkey(bool input);
std::vector<Hotkey> hotkey_choices(const Hotkey &h, bool input);
Settings load_settings(const std::filesystem::path &data);
// "" or the error. Written whole, then renamed.
std::string save_settings(const std::filesystem::path &data, const Settings &s);
// Load, change, save as one step (one lock for every thread: an AI answer's recall and a click in Settings).
std::string update_settings(const std::filesystem::path &data, const std::function<void(Settings &)> &change);

}  // namespace lexipeek
