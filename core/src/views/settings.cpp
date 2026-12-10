// Settings' panes (InkPeek's MainActivity sections and *Settings.kt, its ⚙ page as General): rows and their changes.
#include <algorithm>
#include <array>
#include "lexipeek/ai.hpp"
#include "lexipeek/l10n.hpp"
#include "lexipeek/study.hpp"
#include "lexipeek/views.hpp"
#include "text/text.hpp"

namespace lexipeek {

namespace {

using Kind = SettingRow::Kind;

// Choices: the value and its text's key.
const std::vector<std::pair<std::string, std::string>> phrase_opens{{"offline", "open_offline"}, {"ai", "open_ai"},       {"dict", "open_dict"},
                                                                    {"analysis", "a_analysis"},  {"context", "a_context"}};
// Beside the icon at the selection (spec M12): nothing, a word's translation, words and phrases.
const std::vector<std::pair<std::string, std::string>> peeks{{"", "peek_none"}, {"words", "peek_words"}, {"phrases", "peek_phrases"}};
// The "method" choice's indexes: none (the first available), the methods, off.
const std::vector<std::string> methods{"", "fast", "direct", "llm", "off"};
const std::vector<int> widths{360, 400, 460, 520};
const std::vector<std::string> width_names{"width_narrow", "width_medium", "width_wide", "width_widest"};
const std::vector<int> sizes{12, 13, 14, 15, 16, 18};
const std::vector<std::pair<std::string, std::string>> fonts{{"", "ui_lang_system"}, {"serif", "font_serif"}, {"rounded", "font_rounded"}, {"mono", "font_mono"}};
const std::vector<int> heights{30, 45, 60, 75};
const std::vector<std::pair<std::string, std::string>> theme_names{{"", "theme_system"}, {"light", "theme_light"}, {"dark", "theme_dark"}};
const std::vector<int> keeps_min{1, 5, 15, 60, 0};
const std::vector<int> speech_keeps{1, 3, 5, 15, 60, 0};
// Each UI language by its own name.
const std::vector<std::pair<std::string, std::string>> ui_langs{{"", ""},         {"en", "English"},  {"ru", "Русский"},   {"de", "Deutsch"},
                                                                {"fr", "Français"}, {"es", "Español"}, {"it", "Italiano"}, {"pt", "Português"},
                                                                {"pl", "Polski"}};
// InkPeek's pack sections (CardSettings.buildArticle): key; sec_<key> and sec_<key>_d are their texts.
const std::vector<std::string> sections{"rel", "syn", "expr", "forms", "ety"};
// About: the packs' sources and their licenses (title, about key, URL).
const std::vector<std::array<std::string, 3>> licenses{
    {"Wiktionary", "lic_wiktionary", "https://creativecommons.org/licenses/by-sa/4.0/"},
    {"Mozilla", "lic_mozilla", "https://www.mozilla.org/MPL/2.0/"},
    {"OPUS-MT", "lic_opus", "https://creativecommons.org/licenses/by/4.0/"},
    {"Hy-MT2", "lic_hymt", "https://www.apache.org/licenses/LICENSE-2.0"},
    {"Qwen3-TTS", "lic_qwen", "https://www.apache.org/licenses/LICENSE-2.0"},
    {"fastText lid.176", "lic_langid", "https://creativecommons.org/licenses/by-sa/3.0/"},
    {"LexiPeek", "lic_third", "https://github.com/kafeg/lexipeek/blob/main/THIRD_PARTY_NOTICES.txt"}};

template <class T>
int index_of(const std::vector<T> &xs, const T &x) {
  auto i = std::find(xs.begin(), xs.end(), x);
  return i == xs.end() ? 0 : static_cast<int>(i - xs.begin());
}

template <class K>
int index_of(const std::vector<std::pair<K, std::string>> &xs, const K &k) {
  for (size_t i = 0; i < xs.size(); i++)
    if (xs[i].first == k) return static_cast<int>(i);
  return 0;
}

// The choices' texts by their keys.
template <class K>
std::vector<std::string> names(const std::vector<std::pair<K, std::string>> &xs) {
  std::vector<std::string> out;
  for (auto &x : xs) out.push_back(tr(x.second));
  return out;
}

std::vector<std::string> names(const std::vector<std::string> &keys) {
  std::vector<std::string> out;
  for (auto &k : keys) out.push_back(tr(k));
  return out;
}

// The answer languages offered: the packs', the current one first when they lack it.
std::vector<std::string> answer_codes(const Settings &s, const SettingsState &st) {
  auto a = st.answers;
  if (std::find(a.begin(), a.end(), s.answer) == a.end()) a.insert(a.begin(), s.answer);
  return a;
}

SettingRow heading(std::string title, std::string about = "") { return {Kind::heading, "", std::move(title), std::move(about)}; }

SettingRow toggle(std::string key, std::string title, std::string about, bool on) {
  SettingRow r{Kind::toggle, std::move(key), std::move(title), std::move(about)};
  r.on = on;
  return r;
}

SettingRow choice(std::string key, std::string title, std::string about, std::vector<std::string> choices, int selected) {
  SettingRow r{Kind::choice, std::move(key), std::move(title), std::move(about)};
  r.choices = std::move(choices), r.selected = selected;
  return r;
}

SettingRow valued(Kind kind, std::string key, std::string title, std::string about, std::string value) {
  SettingRow r{kind, std::move(key), std::move(title), std::move(about)};
  r.value = std::move(value);
  return r;
}

// The language you learn for the answer language (InkPeek's refreshStudy): Off or one with its pack answer → X
// installed; those offered without it are named in the about.
std::vector<std::string> study_choices(const Settings &s, const SettingsState &st) {
  std::vector<std::string> out;
  for (auto &x : study_offered(s.answer, st.installed_pairs)) out.push_back(x);
  std::stable_sort(out.begin(), out.end(), [](auto &a, auto &b) { return language_name(a) < language_name(b); });
  return out;
}

SettingRow study_row(const Settings &s, const SettingsState &st) {
  auto codes = study_choices(s, st);
  auto all = st.pairs;
  all.insert(all.end(), st.installed_pairs.begin(), st.installed_pairs.end());
  std::string about = tr("study_d");
  if (study_offered(s.answer, all).empty()) about = tr("study_none", {language_name(s.answer)});
  std::string missing;  // one line for all: "No pack en → es, fr yet: get it in Packs"
  for (auto &x : study_offered(s.answer, st.pairs))
    if (std::find(codes.begin(), codes.end(), x) == codes.end()) missing += (missing.empty() ? "" : ", ") + x;
  if (!missing.empty()) about += " " + tr("study_no_pack", {s.answer + " → " + missing});
  std::vector<std::string> names{tr("mt_off_t")};
  for (auto &x : codes) names.push_back(language_name(x));
  auto i = s.study.find(s.answer);
  int selected = 0;
  if (i != s.study.end() && !i->second.empty())
    if (auto at = std::find(codes.begin(), codes.end(), i->second.front()); at != codes.end()) selected = static_cast<int>(at - codes.begin()) + 1;
  return choice("study", tr("study_t", {language_name(s.answer)}), about, names, selected);
}

// "Keep the model in memory", beside the model it keeps (the translation's methods, Read aloud's voice model).
SettingRow keep_row(const std::string &key, const std::string &about, const std::vector<int> &mins, int value) {
  std::vector<std::string> keeps;
  for (auto m : mins) keeps.push_back(m == 0 ? tr("keep_forever") : m == 60 ? tr("keep_hour") : tr("keep_min", {digits(m)}));
  return choice(key, tr("keep_t"), about, keeps, index_of(mins, value));
}

std::vector<SettingRow> translation(const Settings &s, const SettingsState &st) {
  std::vector<SettingRow> rows;
  if (!st.has_pair)
    rows.push_back(valued(Kind::button, "setup", tr("setup_none_t"), tr("setup_none_d"), tr("setup_btn")));
  std::vector<std::string> langs;
  auto codes = answer_codes(s, st);
  for (auto &c : codes) langs.push_back(language_name(c));
  rows.push_back(choice("answer", tr("answer_t"), tr("answer_d"), langs, index_of(codes, s.answer)));
  rows.push_back(study_row(s, st));
  auto english = toggle("mt_english", tr("mt_english_t"), tr("mt_english_about"), s.mt_english);
  english.enabled = !s.mt_off && (!s.method || *s.method == Method::fast);  // only Fast goes through English
  rows.push_back(english);
  // The methods as InkPeek's cards: what each does, what it needs for the installed pairs, why it cannot run here.
  auto gb = [](int mb) { return decimal(mb / 1024.0); };
  auto where = st.device.gpu.empty() ? tr("mt_gpu_none") : tr("mt_gpu", {st.device.gpu});
  rows.push_back(heading(tr("mt_t"), st.device.ram_mb > 0 ? tr("mt_this", {gb(st.device.ram_mb), tr(st.device.features.empty() ? "mt_no" : "mt_yes")}) + " " + where : ""));
  auto picked = s.method.value_or(Method::fast);
  if (!st.methods.empty()) {
    SettingRow off{Kind::method, "method", tr("mt_off_t"), tr("mt_off_d")};
    off.value = "off", off.on = s.mt_off, off.selected = index_of(methods, std::string("off"));
    rows.push_back(off);
  }
  for (auto &m : st.methods) {
    auto id = std::string(method_name(m.method));
    SettingRow r{Kind::method, "method", method_title(m.method), tr("mt_" + id + "_d")};
    r.value = id, r.on = !s.mt_off && m.method == picked, r.enabled = m.cannot.empty();
    r.selected = index_of(methods, id);  // the "method" choice's index: a click chooses it
    std::vector<std::string> lines;
    if (!m.cannot.empty()) lines.push_back(m.cannot);
    else if (m.method != Method::fast && m.models > 0)
      lines.push_back(tr("mt_need", {digits(m.models), size_text(m.size)}) + (m.missing.empty() ? " · " + tr("mt_have") : ""));
    if (m.cannot.empty() && !m.bare.empty()) {
      lines.push_back(tr("mt_none_for", {text::join(m.bare)}));
    }
    for (auto &l : lines) r.detail += (r.detail.empty() ? "" : "\n") + l;
    if (m.cannot.empty() && !m.missing.empty()) {
      r.ids = m.missing;
      r.button = tr("download_size", {size_text(m.left)});
    }
    if (st.downloading == id) r.progress = st.progress;
    rows.push_back(r);
  }
  rows.push_back(keep_row("keep_model", tr("keep_d"), keeps_min, s.keep_model));
  if (!st.download_error.empty()) rows.push_back(valued(Kind::status, "download_error", tr("failed", {st.download_error}), "", ""));
  return rows;
}

// What a phrase can open on with these settings (InkPeek's Opening.choices): AI ones only when AI and the module are on.
std::vector<std::pair<std::string, std::string>> opens(const Settings &s) {
  bool on = ai::provider(s.ai.provider) != nullptr;
  std::vector<std::pair<std::string, std::string>> out;
  for (auto &o : phrase_opens) {
    if (o.first == "ai" && !(on && s.ai.translate && ai::module_on(ai::Ask::quick, s.ai))) continue;
    if (o.first == "analysis" && !(on && ai::module_on(ai::Ask::analysis, s.ai))) continue;
    if (o.first == "context" && !(on && ai::module_on(ai::Ask::context, s.ai))) continue;
    out.push_back(o);
  }
  return out;
}

std::vector<SettingRow> opening(const Settings &s) {
  auto o = opens(s);
  std::vector<std::string> titles;
  for (auto &x : o) titles.push_back(tr(x.second) + (x.first == "analysis" || x.first == "context" ? " " + tr("tab_ai") : ""));
  std::vector<SettingRow> rows{choice("phrase_open", tr("phrase_open"), tr("phrase_open_about"), titles, index_of(o, s.card.phrase_open)),
          toggle("history", tr("look_history"), tr("look_history_d"), s.card.history),
          toggle("selection_icon", tr("icon_t"), tr("icon_d"), s.selection_icon)};
  std::vector<std::string> peek_titles;
  for (auto &x : peeks) peek_titles.push_back(tr(x.second));
  if (s.selection_icon) rows.push_back(choice("selection_peek", tr("peek_t"), tr("peek_d"), peek_titles, index_of(peeks, s.selection_peek)));
  if (s.selection_icon && !s.selection_peek.empty()) rows.push_back(toggle("selection_peek_grammar", tr("peek_grammar_t"), tr("peek_grammar_d"), s.selection_peek_grammar));
  if (ui_platform() == "linux") rows.resize(2);  // no icon at the selection there (spec M10)
  rows.push_back(toggle("pin_moved", tr("pin_moved_t"), tr("pin_moved_d"), s.pin_moved));
  return rows;
}

std::string mark(bool edited, const std::string &about) { return edited ? tr("prompt_edited") + " · " + about : about; }

bool edited(const Settings &s, const std::string &id) { return s.ai.prompts.contains(id); }

// AI → Connection (InkPeek's AiSettings.buildMain): provider, its server or program, key, model, answers, style, a test.
std::vector<SettingRow> connection(const Settings &s, const SettingsState &st) {
  auto &ps = ai::providers();
  std::vector<std::string> titles{tr("ai_none")};
  int at = 0;
  for (size_t i = 0; i < ps.size(); i++) {
    titles.push_back(ps[i].id == "custom" ? tr("ai_custom") : ps[i].title);
    if (ps[i].id == s.ai.provider) at = static_cast<int>(i) + 1;
  }
  std::vector<SettingRow> rows{choice("ai_provider", tr("ai_title"), tr(s.ai.provider.empty() ? "ai_title_d" : "ai_title_on"), titles, at)};
  auto *p = ai::provider(s.ai.provider);
  if (!p) return rows;
  if (p->id == "custom") {
    std::vector<std::string> pre{"—"};
    for (auto &x : ai::presets()) pre.push_back(x.name);
    rows.push_back(choice("ai_preset", tr("preset_pick"), tr("server_d"), pre, 0));
    auto url = valued(Kind::text, "ai_url", tr("server_t"), tr("server_url"), s.ai.url);
    url.placeholder = ai::presets().front().url;
    rows.push_back(url);
  }
  if (p->cli) {
    auto i = s.ai.commands.find(p->id);
    auto cmd = valued(Kind::text, "ai_command", tr("ai_cli_t"), tr("ai_cli_d"), i == s.ai.commands.end() ? "" : i->second);
    cmd.placeholder = p->id == "codex-cli" ? "codex" : "claude";
    rows.push_back(cmd);
  } else {
    auto key = valued(Kind::secret, "ai_key", tr("key_t"), st.ai_key ? tr("key_saved") : p->key ? tr("key_missing") : tr("key_optional"), "");
    key.on = st.ai_key;
    rows.push_back(key);
  }
  auto i = s.ai.models.find(p->id);
  auto m = valued(Kind::model, "ai_model", tr("model_t"), tr(p->cli ? "model_cli_d" : "model_d"), i == s.ai.models.end() ? "" : i->second);
  m.placeholder = p->model;
  m.on = p->list;
  rows.push_back(m);
  rows.push_back(heading(tr("ai_answers_t")));
  auto go = valued(Kind::button, "answer_lang", tr("ans_row", {language_name(s.answer)}), tr("ans_lang_d"), tr("open_btn"));
  go.go_section = SettingsSection::languages, go.go_tab = 1;  // Translation
  rows.push_back(go);
  auto style = valued(Kind::button, "edit", tr("prompt_system_t"), mark(edited(s, "system"), tr("prompt_system_d")), tr("edit_btn"));
  style.edit = "system";
  rows.push_back(style);
  auto test = valued(Kind::button, "ai_test", tr("ai_test_t"), st.ai_testing ? tr("ai_testing") : st.ai_test.empty() ? tr("ai_test_d") : st.ai_test,
                     tr("ai_test_btn"));
  test.enabled = !st.ai_testing;
  rows.push_back(test);
  return rows;
}

// AI → Modules (InkPeek's refreshModules): AI translation, then each module's parts with ✎, then asking ahead.
std::vector<SettingRow> modules(const Settings &s) {
  std::vector<SettingRow> rows{heading(tr("prompt_quick_t"))};
  bool quick = false;
  for (auto &k : ai::keys(ai::Ask::quick)) quick |= edited(s, "quick." + k.name);
  auto tr_row = toggle("ai_translate", tr("ai_tr_t"), mark(quick, tr("ai_tr_d")), s.ai.translate);
  tr_row.edit = "quick";
  rows.push_back(tr_row);
  for (auto a : {ai::Ask::analysis, ai::Ask::context}) {
    auto sec = ai::section(a);
    rows.push_back(heading(tr("a_" + sec), tr("a_" + sec + "_d")));
    auto on = ai::active(a, s.ai);
    for (auto &k : ai::keys(a)) {
      auto id = sec + "." + k.name;
      bool picked = std::any_of(on.begin(), on.end(), [&](auto &x) { return x.name == k.name; });
      auto r = toggle("ai_key." + id, tr("ak_" + k.name), mark(edited(s, id), tr("ak_" + k.name + "_d")), picked);
      r.edit = id;
      rows.push_back(r);
    }
  }
  rows.push_back(heading(tr("ai_requests_t")));
  rows.push_back(toggle("ai_prefetch", tr("prefetch_t"), tr("prefetch_d"), s.ai.prefetch));
  auto reset = valued(Kind::button, "ai_reset", tr("reset_prompts_t"), tr("reset_prompts_d"), tr("prompt_reset"));
  reset.enabled = !s.ai.prompts.empty();
  rows.push_back(reset);
  return rows;
}

std::vector<SettingRow> article(const Settings &s) {
  std::vector<SettingRow> rows{choice("full", tr("dict_view_t"), tr("dict_view_d"), names({"dict_short", "dict_full_entries"}), s.card.full ? 1 : 0)};
  rows.push_back(heading(tr("pack_use")));
  rows.push_back(toggle("grammar", tr("pack_gram_t"), tr("pack_gram_d"), s.card.grammar));
  for (auto &key : sections) {
    bool on = std::find(s.card.sections.begin(), s.card.sections.end(), key) != s.card.sections.end();
    rows.push_back(toggle("section." + key, tr("sec_" + key), tr("sec_" + key + "_d"), on));
  }
  rows.push_back(heading(tr("lang_own_tab")));
  auto order = valued(Kind::button, "order", tr("order_t"), tr("order_about"), tr("open_btn"));
  order.go_section = SettingsSection::languages, order.go_tab = 2;  // Other dictionaries: the order
  rows.push_back(order);
  return rows;
}

// The font's values: the 4 kinds, the installed families, the one kept after it was uninstalled.
std::vector<std::string> font_values(const Settings &s, const SettingsState &st) {
  std::vector<std::string> v;
  for (auto &f : fonts) v.push_back(f.first);
  for (auto &f : st.fonts)
    if (!f.empty() && std::find(v.begin(), v.end(), f) == v.end()) v.push_back(f);
  if (std::find(v.begin(), v.end(), s.card.font) == v.end()) v.push_back(s.card.font);
  return v;
}

std::vector<SettingRow> appearance(const Settings &s, const SettingsState &st) {
  std::vector<std::string> size_names, height_names;
  for (auto n : sizes) size_names.push_back(tr("unit_pt", {std::to_string(n)}));
  for (auto n : heights) height_names.push_back(std::to_string(n) + " %");
  std::vector<std::string> themes;
  for (auto &t : theme_names) themes.push_back(tr(t.second));
  auto values = font_values(s, st);
  auto font_names = names(fonts);
  font_names.insert(font_names.end(), values.begin() + static_cast<long>(fonts.size()), values.end());
  return {choice("theme", tr("look_theme"), tr("look_theme_d"), themes, index_of(theme_names, s.theme)),
          choice("width", tr("look_width"), tr("width_d"), names(width_names), index_of(widths, s.card.width)),
          choice("text", tr("look_text"), tr("look_text_d"), size_names, index_of(sizes, s.card.text)),
          choice("font", tr("look_font"), tr("font_d"), font_names, index_of(values, s.card.font)),
          choice("height", tr("height_t"), tr("height_d"), height_names, index_of(heights, s.card.height))};
}

// Sync → Sync: what syncs, the folder (picked by the shell), its state, this device; the backups (Export… / Import…,
// done by the shell through Engine::backup / restore); how to keep the folder the same everywhere.
std::vector<SettingRow> sync_rows(const SettingsState &st) {
  auto &s = st.sync;
  std::vector<SettingRow> rows;
  rows.push_back(heading(tr("sync_what_t"), tr("hy_what")));
  rows.push_back(valued(Kind::button, "sync_folder", tr("sync_folder_t"), s.folder.empty() ? tr("sync_folder_none") : s.folder,
                        tr(s.folder.empty() ? "sync_choose" : "sync_change")));
  if (!s.folder.empty()) {
    auto state = !s.reachable ? tr("sync_away") : !s.error.empty() ? tr("failed", {s.error})
                 : !s.read ? tr("sync_not_read")
                 : s.wrote ? tr("sync_read_wrote", {text::local_time(s.read), text::local_time(s.wrote)})
                           : tr("sync_read", {text::local_time(s.read)});
    auto r = valued(Kind::status, "sync_state", tr("sync_state_t"), tr("sync_state_d"), state);
    r.on = s.reachable && s.error.empty() && s.read;
    rows.push_back(r);
  }
  rows.push_back(valued(Kind::status, "sync_device", tr("sync_device_t"), s.name.empty() ? "—" : s.name, s.device));
  rows.push_back(heading(tr("backup_t"), tr("backup_d")));
  rows.push_back(valued(Kind::button, "backup_export", tr("backup_export_t"), tr("backup_export_d"), tr("export_btn")));
  rows.push_back(valued(Kind::button, "backup_import", tr("backup_import_t"), tr("backup_import_d"), tr("import_btn")));
  if (!st.backup_said.empty()) rows.push_back(valued(Kind::status, "backup_said", tr("backup_last_t"), st.backup_said, ""));
  rows.push_back(heading(tr("sync_hint_t"), tr("sync_hint")));  // last: a heading with no rows under it
  return rows;
}

// General (InkPeek's ⚙ page in desktop form): System (Accessibility, login, the app's language)
// · Hotkeys (the keys, per-app rules).
std::vector<SettingRow> general(const Settings &s, const SettingsState &st, int tab) {
  if (tab == 1)
    return {valued(Kind::hotkey, "lookup", tr("hk_lookup_t"), tr("hk_lookup_d"), ""),
            valued(Kind::hotkey, "input", tr("hk_input_t"), tr("hk_input_d"), ""),
            heading(tr("apps_t")),
            valued(Kind::apps, "ignore_apps", tr("ignore_apps_t"), tr("ignore_apps_d"), "")};
  std::vector<SettingRow> rows;
  auto access = tr("access_d", {st.input});
  if (ui_platform() != "mac") {
    // Windows reads the selection without a permission.
  } else if (st.trusted) {
    auto r = valued(Kind::status, "access", tr("access_t"), access, tr("allowed"));
    r.on = true;
    rows.push_back(r);
  } else {
    rows.push_back(valued(Kind::button, "access", tr("access_t"), access, tr("allow_btn")));
  }
  rows.push_back(toggle("open_at_login", tr("login_t"), tr("login_d"), st.login));
  std::vector<std::string> langs{tr("ui_lang_system")};
  for (size_t i = 1; i < ui_langs.size(); i++) langs.push_back(ui_langs[i].second);
  rows.push_back(choice("ui_lang", tr("ui_lang"), tr("ui_lang_about"), langs, index_of(ui_langs, s.ui_lang)));
  return rows;
}

// Read aloud (spec M9, M11): on / off, the engine, and the natural voice's own rows (its model, the GPU, how long it
// stays, Female · Male, the voices from a recording) — the system voices have none of them.
std::vector<SettingRow> speech_rows(const Settings &s, const SettingsState &st) {
  auto &sp = s.speech;
  std::vector<SettingRow> rows{toggle("speech_on", tr("read_on_t"), tr("read_on_d"), sp.on)};
  auto about = tr("read_engine_d");
  if (!sp.natural) about += "\n" + tr("read_system_where");
  rows.push_back(choice("speech_engine", tr("read_engine_t"), about, names({"read_engine_system", "read_engine_natural"}), sp.natural ? 1 : 0));
  if (!sp.natural) return rows;
  SettingRow m{Kind::method, "speech_model", tr("read_model_t"), tr("read_model_d")};
  m.value = "speech", m.on = st.speech_installed, m.enabled = st.speech_built;
  m.detail = !st.speech_built ? tr("read_not_built")
                              : tr("read_model_need", {size_text(speech::model_bytes()), decimal(speech::model_memory_mb / 1000.0)}) + " · " +
                                    tr(st.speech_installed ? "read_model_have" : "read_model_missing");
  if (!st.download_error.empty() && st.downloading.empty()) m.detail += " · " + st.download_error;
  if (st.downloading == "speech") m.progress = st.progress;
  else if (!st.speech_installed && st.speech_built) m.button = tr("download");
  rows.push_back(m);
  if (st.speech_installed)
    rows.push_back(valued(Kind::button, "speech_remove", tr("read_remove_t"), tr("read_remove_d", {size_text(speech::model_bytes())}), tr("remove")));
  rows.push_back(toggle("speech_gpu", tr("read_gpu_t"), tr("read_gpu_d"), sp.gpu));
  rows.push_back(keep_row("speech_keep", tr("read_keep_d"), speech_keeps, sp.keep));
  rows.push_back(choice("speech_voice", tr("read_voice_t"), tr("read_voice_d"), names({"read_female", "read_male"}), sp.male ? 1 : 0));
  rows.push_back(heading(tr("read_own_t"), tr("read_own_d")));
  for (auto &v : st.voices) {
    bool on = std::find(sp.off.begin(), sp.off.end(), v.id) == sp.off.end();
    auto title = language_name(v.lang) + " · “" + v.text + "”";
    rows.push_back(toggle("voice." + v.id, title, tr("read_own_rec"), on));
    if (v.source == "own") rows.push_back(valued(Kind::button, "voice_remove." + v.id, tr("read_own_remove"), title, tr("remove")));
  }
  rows.push_back(valued(Kind::button, "speech_add", tr("read_add_t"), tr("read_add_d"), tr("read_add_btn")));
  return rows;
}

// Sync → Anki: how it works, the binding on, the connection (the step that fails), the voice model for audio, what waits
// and "Send now", the three decks (each on or off, its counts, picked from Anki's or typed), the note type, AnkiWeb; the
// address and AnkiConnect's key last.
std::vector<SettingRow> anki_rows(const Settings &s, const SettingsState &st) {
  auto &a = s.anki;
  auto &k = st.anki;
  std::vector<SettingRow> rows{heading(tr("anki_how_t"), tr("anki_how_d") + "\n" + tr("anki_inkpeek")), toggle("anki_on", tr("anki_on_t"), tr("anki_on_d"), a.on)};
  // The connection under its title: the Check's answer, else the binding's last one; green, red, grey while checking.
  bool known = st.anki_checked || k.probed;
  auto c = st.anki_checked ? st.anki_check : k.check;
  bool down = known && c.code != anki::Code::ok;
  using Tone = SettingRow::Tone;
  auto check = valued(Kind::button, "anki_check", tr("anki_check_t"), tr("anki_check_d"), tr("anki_check_btn"));
  auto step = [&](const char *t, const char *d) { check.about = tr(t) + " — " + tr(d), check.tone = Tone::bad; };
  if (st.anki_checking) check.about = tr("anki_checking");
  else if (known) switch (c.code) {
      case anki::Code::ok: check.about = "✓ " + c.text, check.tone = Tone::good; break;
      case anki::Code::not_running:
        st.anki_app ? step("anki_no_addon_t", "anki_no_addon_d") : step("anki_not_running_t", "anki_not_running_d");
        break;
      case anki::Code::need_key: step("anki_need_key_t", "anki_need_key_d"); break;
      default: check.about = c.text, check.tone = Tone::bad; break;
    }
  check.enabled = !st.anki_checking;
  rows.push_back(check);
  // What waits: orange, red while Anki does not take it; green when nothing does.
  auto waits = [&](int waiting) { return waiting == 0 ? Tone::good : down || k.refused > 0 ? Tone::bad : Tone::warn; };
  if (a.on && !k.voice) {
    bool system = !s.speech.natural;  // the audio of a note is the natural voice's: a system one is said, not kept
    auto voice = valued(Kind::button, "anki_voice", tr(system ? "anki_natural_t" : "anki_voice_t"),
                        tr(system ? "anki_natural_d" : "anki_voice_d"), tr("open_btn"));
    voice.go_section = SettingsSection::speech, voice.go_tab = 0;
    rows.push_back(voice);
  }
  if (a.on) {
    int audio = k.words.audio + k.phrases.audio + k.history.audio;
    std::string state = k.sending ? tr("anki_sending") : k.waiting > 0 ? tr("anki_waiting", {digits(k.waiting)}) : tr("anki_all_sent");
    if (k.voice && audio > 0) state += " · " + tr("anki_making", {digits(audio)});
    if (!k.text.empty()) state += " · " + k.text;
    auto now = valued(Kind::button, "anki_send", tr("anki_send_t"), state, tr("anki_send_btn"));
    now.enabled = !k.sending && k.waiting > 0;
    now.tone = k.sending ? Tone::none : waits(k.waiting);
    rows.push_back(now);
  }
  rows.push_back(heading(tr("anki_decks_t"), tr("anki_decks_d")));
  auto decks = c.decks;
  auto deck = [&](const std::string &id, bool on, const std::string &name, const std::string &def, const anki::Count &n) {
    auto counts = tr("anki_counts", {digits(n.sent), digits(n.waiting), digits(n.audio)});
    rows.push_back(toggle("anki_" + id + "_on", tr("anki_" + id + "_t"), on && a.on ? counts : tr("anki_" + id + "_d"), on));
    if (on && a.on && n.sent + n.waiting > 0) rows.back().tone = waits(n.waiting);
    if (!on) return;
    auto r = valued(Kind::text, "anki_" + id, tr("anki_deck_t"), tr("anki_deck_d"), name);
    r.placeholder = def;
    r.choices = decks;  // Anki's decks to pick from; a new name is typed
    if (std::find(r.choices.begin(), r.choices.end(), name) == r.choices.end()) r.choices.insert(r.choices.begin(), name);
    rows.push_back(r);
  };
  AnkiSettings d;
  deck("words", a.words_on, a.words, d.words, k.words);
  deck("phrases", a.phrases_on, a.phrases, d.phrases, k.phrases);
  deck("history", a.history_on, a.history, d.history, k.history);
  rows.push_back(heading(tr("anki_notes_t")));
  rows.push_back(valued(Kind::status, "anki_model", tr("anki_model_t"), tr("anki_model_d", {text::join(anki::fields, " · ")}), anki::model_name));
  rows.back().on = true;
  rows.push_back(toggle("anki_sync", tr("anki_sync_t"), tr("anki_sync_d"), a.sync));
  rows.push_back(heading(tr("anki_conn_t")));
  auto url = valued(Kind::text, "anki_url", tr("anki_url_t"), tr("anki_url_d"), a.url);
  url.placeholder = d.url;
  rows.push_back(url);
  auto key = valued(Kind::secret, "anki_key", tr("key_t"), st.anki_key ? tr("key_saved") : tr("anki_key_d"), "");
  key.on = st.anki_key;
  rows.push_back(key);
  return rows;
}

}  // namespace

std::vector<std::string> settings_sections() {
  return names({"tab_dicts", "tab_card", "tab_ai", "sec_general", "read_section", "sec_sync"});
}

std::string settings_section_key(SettingsSection section) {
  static const char *keys[] = {"languages", "card", "ai", "general", "read", "sync"};
  return keys[static_cast<int>(section)];
}

std::vector<std::string> settings_tab_keys(SettingsSection section) {
  switch (section) {
    case SettingsSection::languages: return {"packs", "translation", "other-dictionaries"};
    case SettingsSection::card: return {"opening", "article", "appearance"};
    case SettingsSection::ai: return {"connection", "modules"};
    case SettingsSection::general: return {"system", "keys"};
    case SettingsSection::speech: return {};
    case SettingsSection::sync: return {"sync", "anki"};
  }
  return {};
}

std::vector<std::string> settings_tabs(SettingsSection section) {
  switch (section) {
    case SettingsSection::languages: return names({"lang_packs", "lang_translation", "lang_own"});
    case SettingsSection::card: return names({"card_open", "lang_article", "card_look"});
    case SettingsSection::ai: return names({"ai_connect", "ai_modules"});
    case SettingsSection::general: return names({"system_t", "hotkeys_t"});
    case SettingsSection::speech: return {};
    case SettingsSection::sync: return names({"sync_t", "anki_tab"});
  }
  return {};
}

std::vector<std::string> about_tabs() { return names({"ht_about", "licenses_tab"}); }

std::vector<SettingRow> about_rows(const SettingsState &st, int tab) {
  std::vector<SettingRow> rows;
  if (tab == 1) {
    rows.push_back(heading(tr("licenses_t")));
    for (auto &[title, about, url] : licenses) rows.push_back(valued(Kind::link, "license", title, tr(about), url));
    return rows;
  }
  rows.push_back(valued(Kind::status, "version", "LexiPeek " + st.version, tr("about_d"), ""));
  auto upd = valued(Kind::button, "updates", tr("check_t"), st.checking ? tr("checking") : st.update.empty() ? tr("update_never") : st.update,
                    tr("check_now"));
  upd.enabled = !st.checking;
  rows.push_back(upd);
  if (!st.update_url.empty()) rows.push_back(valued(Kind::link, "release", tr("update_get", {st.update_version}), tr("update_get_d"), st.update_url));
  rows.push_back(valued(Kind::link, "source", tr("source_t"), "github.com/kafeg/lexipeek", "https://github.com/kafeg/lexipeek"));
  rows.push_back(valued(Kind::link, "inkpeek", "InkPeek", tr("inkpeek_d"), "https://github.com/kafeg/inkpeek"));
  return rows;
}

SettingsPage settings_view(SettingsSection section, int tab, const Settings &s, const SettingsState &st) {
  SettingsPage p;
  p.sections = settings_sections();
  p.tabs = settings_tabs(section);
  p.tab = p.tabs.empty() ? 0 : std::clamp(tab, 0, static_cast<int>(p.tabs.size()) - 1);
  switch (section) {
    case SettingsSection::languages:
      if (p.tab == 0) p.pane = "packs";
      else if (p.tab == 1) p.rows = translation(s, st);
      else p.pane = "other";
      break;
    case SettingsSection::card:
      p.rows = p.tab == 0 ? opening(s) : p.tab == 1 ? article(s) : appearance(s, st);
      break;
    case SettingsSection::ai: p.rows = p.tab == 0 ? connection(s, st) : modules(s); break;
    case SettingsSection::general: p.rows = general(s, st, p.tab); break;
    case SettingsSection::speech: p.rows = speech_rows(s, st); break;
    case SettingsSection::sync: {
      // A tab by its key: Sync, Anki.
      auto key = settings_tab_keys(section).at(static_cast<size_t>(p.tab));
      if (key == "sync") p.rows = sync_rows(st);
      else if (key == "anki") p.rows = anki_rows(s, st);
      break;
    }
  }
  return p;
}

void settings_toggle(Settings &s, const std::string &key, bool on) {
  if (key == "mt_english") s.mt_english = on;
  else if (key == "grammar") s.card.grammar = on;
  else if (key == "selection_icon") s.selection_icon = on;
  else if (key == "selection_peek_grammar") s.selection_peek_grammar = on;
  else if (key == "pin_moved") s.pin_moved = on;
  else if (key == "history") s.card.history = on;
  else if (key == "open_at_login") s.open_at_login = on;
  else if (key == "ai_translate") s.ai.translate = on;
  else if (key == "ai_prefetch") s.ai.prefetch = on;
  else if (key == "speech_on") s.speech.on = on;
  else if (key == "speech_gpu") s.speech.gpu = on;
  else if (key == "anki_on") s.anki.on = on;
  else if (key == "anki_words_on") s.anki.words_on = on;
  else if (key == "anki_phrases_on") s.anki.phrases_on = on;
  else if (key == "anki_history_on") s.anki.history_on = on;
  else if (key == "anki_sync") s.anki.sync = on;
  else if (key.starts_with("voice.")) {
    auto &off = s.speech.off;
    off.erase(std::remove(off.begin(), off.end(), key.substr(6)), off.end());
    if (!on) off.push_back(key.substr(6));
  }
  else if (key.starts_with("ai_key.")) {
    // An answer key off or on: kept only when it differs from its default (an extra one is off).
    auto id = key.substr(7);
    auto dot = id.find('.');
    for (auto a : {ai::Ask::quick, ai::Ask::analysis, ai::Ask::context})
      for (auto &k : ai::keys(a))
        if (dot != std::string::npos && ai::section(a) == id.substr(0, dot) && k.name == id.substr(dot + 1)) {
          if (on == !k.extra) s.ai.picked.erase(id);
          else s.ai.picked[id] = on;
        }
  }
  else if (key.starts_with("section.")) {
    auto k = key.substr(8);
    auto &v = s.card.sections;
    v.erase(std::remove(v.begin(), v.end(), k), v.end());
    if (on) {
      // Kept in the card's order (rel, syn, expr, forms, ety).
      std::vector<std::string> all;
      for (auto &x : sections)
        if (x == k || std::find(v.begin(), v.end(), x) != v.end()) all.push_back(x);
      v = all;
    }
  }
}

void settings_choose(Settings &s, const std::string &key, int i, const SettingsState &st) {
  auto at = [&](const auto &xs) { return xs.at(static_cast<size_t>(std::clamp(i, 0, static_cast<int>(xs.size()) - 1))); };
  // Behind a first "Off" / "Fill in from a preset…".
  auto at1 = [&](const auto &xs) { return xs.at(static_cast<size_t>(std::clamp(i - 1, 0, static_cast<int>(xs.size()) - 1))); };
  if (key == "answer") s.answer = at(answer_codes(s, st));
  else if (key == "selection_peek") s.selection_peek = at(peeks).first;
  else if (key == "study") {
    auto codes = study_choices(s, st);
    if (i <= 0 || codes.empty()) s.study.erase(s.answer);
    else s.study[s.answer] = {at1(codes)};
  }
  else if (key == "method") {
    s.mt_off = at(methods) == "off";
    s.method = method_from(at(methods));
  }
  else if (key == "phrase_open") s.card.phrase_open = at(opens(s)).first;
  else if (key == "ai_provider") s.ai.provider = i <= 0 ? "" : at1(ai::providers()).id;
  else if (key == "ai_preset" && i > 0) s.ai.url = at1(ai::presets()).url;
  else if (key == "full") s.card.full = i == 1;
  else if (key == "width") s.card.width = at(widths);
  else if (key == "text") s.card.text = at(sizes);
  else if (key == "font") s.card.font = at(font_values(s, st));
  else if (key == "height") s.card.height = at(heights);
  else if (key == "ui_lang") s.ui_lang = at(ui_langs).first;
  else if (key == "theme") s.theme = at(theme_names).first;
  else if (key == "keep_model") s.keep_model = at(keeps_min);
  else if (key == "speech_engine") s.speech.natural = i == 1;
  else if (key == "speech_voice") s.speech.male = i == 1;
  else if (key == "speech_keep") s.speech.keep = at(speech_keeps);
}

void settings_text(Settings &s, const std::string &key, const std::string &value) {
  auto v = text::trim(value);
  auto set = [&](std::map<std::string, std::string> &m) {
    if (v.empty()) m.erase(s.ai.provider);
    else m[s.ai.provider] = v;
  };
  if (key == "ai_url") s.ai.url = v;
  else if (key == "ai_command") set(s.ai.commands);
  else if (key == "ai_model") set(s.ai.models);
  else if (key.starts_with("anki_")) {
    // An empty one is its default again.
    AnkiSettings d;
    auto &a = s.anki;
    if (key == "anki_url") a.url = v.empty() ? d.url : v;
    else if (key == "anki_words") a.words = v.empty() ? d.words : v;
    else if (key == "anki_phrases") a.phrases = v.empty() ? d.phrases : v;
    else if (key == "anki_history") a.history = v.empty() ? d.history : v;
  }
}

PromptEditor prompt_editor(const Settings &s, const std::string &id) {
  PromptEditor e;
  e.cancel = tr("cancel"), e.reset = tr("prompt_reset"), e.save = tr("save");
  auto field = [&](const std::string &fid, const std::string &label, const std::string &original) {
    auto i = s.ai.prompts.find(fid);
    e.fields.push_back({fid, label, i == s.ai.prompts.end() ? original : i->second, original});
  };
  if (id == "system") {
    e.title = tr("prompt_system_t"), e.note = tr("prompt_system_note");
    field("system", "", ai::system_prompt());
    return e;
  }
  e.note = tr("prompt_keys");
  if (id == "quick") {
    e.title = tr("prompt_quick_t") + " · " + tr("tab_ai");
    for (auto &k : ai::keys(ai::Ask::quick)) field("quick." + k.name, k.name, k.about);
    return e;
  }
  for (auto a : {ai::Ask::analysis, ai::Ask::context})
    for (auto &k : ai::keys(a))
      if (ai::section(a) + "." + k.name == id) {
        e.title = tr("ak_" + k.name) + " · " + tr("tab_ai");
        field(id, "", k.about);
      }
  return e;
}

void settings_prompts(Settings &s, const std::vector<std::string> &ids, const std::vector<std::string> &texts) {
  for (size_t i = 0; i < ids.size() && i < texts.size(); i++) {
    std::string original = ids[i] == "system" ? ai::system_prompt() : "";
    for (auto a : {ai::Ask::quick, ai::Ask::analysis, ai::Ask::context})
      for (auto &k : ai::keys(a))
        if (ai::section(a) + "." + k.name == ids[i]) original = k.about;
    auto t = text::trim(texts[i]);
    if (t.empty() || t == original) s.ai.prompts.erase(ids[i]);
    else s.ai.prompts[ids[i]] = t;
  }
}

std::string packs_summary(const std::vector<PairRow> &rows) {
  auto n = std::count_if(rows.begin(), rows.end(), [](const PairRow &r) { return r.installed; });
  return n == 0 ? tr("packs_none") : trn("packs_installed", n);
}

PacksView packs_view(const Manifest &m, const std::map<std::string, std::string> &installed, const Device &device, Method method) {
  PacksView v;
  auto rows = pack_rows(m, installed, device);
  v.summary = packs_summary(rows);
  v.installed_title = tr("installed_t"), v.available_title = tr("available_t");
  if (rows.empty()) v.empty = tr("packs_no_list");
  for (auto &r : rows) {
    PackLine l{r.from + "-" + r.to, r.title, pair_detail(r), {}, {}};
    auto need = missing_ids(m, installed, {r.from, r.to}, method);
    if (!r.installed) {
      l.button = {tr("download"), need, r.title};
      v.available.push_back(l);
      continue;
    }
    auto update = need;
    for (auto *parts : {&r.base, &r.extras})
      for (auto &p : *parts)
        if (p.update) update.push_back(p.id);
    if (!update.empty()) l.button = {tr("update_btn"), update, r.title};
    for (auto &p : r.extras) {
      if (p.installed) l.menu.push_back({tr("remove_x", {p.title}), {p.id}, p.title, true});
      else if (p.cannot.empty()) l.menu.push_back({tr("download_x", {p.title, size_text(p.size)}), {p.id}, p.title});
      else l.menu.push_back({tr("part_cannot", {p.title, p.cannot}), {}, p.title, false, false});
    }
    l.menu.push_back({tr("remove_x", {r.title}), freed_ids(m, installed, {r.from, r.to}), r.title, true, true, !r.extras.empty()});
    v.installed.push_back(l);
  }
  return v;
}

std::string pair_detail(const PairRow &r) {
  std::vector<std::string> parts;
  if (!r.level.empty()) parts.push_back(tr("level_" + r.level));
  if (r.installed) {
    parts.push_back("Mozilla");
    for (auto &p : r.extras)
      if (p.installed) parts.push_back(p.title);
  } else {
    parts.push_back(size_text(r.missing));
  }
  std::string out;
  for (auto &x : parts) out += (out.empty() ? "" : " · ") + x;
  return out;
}

}  // namespace lexipeek
