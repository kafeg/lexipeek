#include "lexipeek/app.hpp"
#include <algorithm>
#include <atomic>
#include <cctype>
#include <chrono>
#include <fstream>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <functional>
#include <memory>
#include <mutex>
#include <vector>
#include "lexipeek/l10n.hpp"
#include "lexipeek/speech.hpp"
#include "ai/ai.hpp"
#include "packs/http.hpp"
#include "text/text.hpp"

namespace lexipeek::app {

namespace {
std::filesystem::path dir(const std::string &data) { return data.empty() ? default_data_dir() : text::path_of(data); }

// Every engine made: an install closes their files of the packs for the moment it replaces one.
std::mutex engines_mu;
std::vector<std::weak_ptr<Core>> engines;

// f with the files of every engine on data closed (each core's without_files around the next).
void without_files(const std::filesystem::path &data, const std::function<void()> &f) {
  std::vector<std::shared_ptr<Core>> on;
  {
    std::lock_guard g(engines_mu);
    std::error_code ec;
    for (auto &w : engines)
      if (auto c = w.lock(); c && std::filesystem::equivalent(c->data(), data, ec)) on.push_back(c);
  }
  std::function<void(size_t)> in = [&](size_t i) { i == on.size() ? f() : on[i]->without_files([&] { in(i + 1); }); };
  in(0);
}
}  // namespace

std::string data_dir() { return text::utf8_of(default_data_dir()); }

std::string isolated(const std::string &data, const std::string &person) {
  namespace fs = std::filesystem;
  std::error_code ec;
  auto same = [&](const fs::path &a, const fs::path &b) {
    auto x = fs::weakly_canonical(a, ec), y = fs::weakly_canonical(b, ec);
    return !x.empty() && x == y;
  };
  auto d = dir(data), p = person.empty() ? person_data_dir() : text::path_of(person);
  if (same(d, p)) return "the data dir is the person's own: " + text::utf8_of(d);
  // Only the packs, read as they are; the store, logs, device, settings, index and the rest are the run's own.
  static const std::vector<std::string> packs{"dicts", "installed.json", "langid.ftz", "llm", "models", "opus", "packs.json", "tts"};
  auto pc = fs::weakly_canonical(p, ec);
  auto under = [&](const fs::path &f) {
    auto c = fs::weakly_canonical(f, ec);
    auto [a, b] = std::mismatch(pc.begin(), pc.end(), c.begin(), c.end());
    return !pc.empty() && a == pc.end();
  };
  for (auto it = fs::directory_iterator(d, ec); !ec && it != fs::directory_iterator(); it.increment(ec)) {
    auto name = text::utf8_of(it->path().filename());
    if (!it->is_symlink(ec)) continue;
    // The index is written: a link of the run's own (a cache kept between runs), never into the person's.
    if (name == "index" ? under(it->path()) : std::find(packs.begin(), packs.end(), name) == packs.end())
      return name + " links outside the run's data dir";
  }
  auto s = load_settings(d);
  if (!s.sync.empty() && fs::exists(p / "settings.json") && load_settings(p).sync == s.sync) return "the sync folder is the person's own: " + s.sync;
  if (ai::provider(s.ai.provider) && !std::getenv("LEXIPEEK_AI_REPLIES")) return "AI is on without LEXIPEEK_AI_REPLIES: it would ask " + s.ai.provider;
  return "";
}
Device device(int ram_mb, const std::vector<std::string> &features, const std::string &arch) {
  return {ram_mb, features, arch, llm_gpu()};
}

void leave(int code) {
  std::fflush(nullptr);
  std::quick_exit(code);
}

Settings settings(const std::string &data) { return load_settings(dir(data)); }
// The shell's whole settings, but what the core writes by itself meanwhile (AI's recall, catalog downloads) kept.
std::string save(const std::string &data, const Settings &s) {
  return update_settings(dir(data), [&](Settings &now) {
    auto recall = now.ai.recall;
    auto got = now.dicts.got;
    auto sync = now.sync;  // set only by Engine::set_sync_folder
    auto forms = now.speech.forms;  // set only by the card's ▶ menu (app::pick_read)
    now = s;
    now.sync = sync;
    now.speech.forms = forms;
    for (auto &[k, v] : recall) now.ai.recall.try_emplace(k, v);
    for (auto &g : got)
      if (std::find(now.dicts.got.begin(), now.dicts.got.end(), g) == now.dicts.got.end()) now.dicts.got.push_back(g);
  });
}
std::string method_id(const Settings &s) { return s.mt_off ? "off" : s.method ? method_id(*s.method) : ""; }
std::string method_id(Method m) { return std::string(method_name(m)); }
void set_method(Settings &s, const std::string &id) {
  s.mt_off = id == "off";
  s.method = method_from(id);
}
std::string language(const std::string &code) { return language_name(code); }

std::string set_language(const std::string &data, const std::string &system) {
  auto s = load_settings(dir(data));
  auto lang = ui_language(s.ui_lang, system);
  set_ui_language(lang);
  // A new install answers in the app's language; an existing settings.json keeps its answer.
  if (!std::filesystem::exists(dir(data) / "settings.json")) update_settings(dir(data), [&](Settings &n) { n.answer = lang; });
  return lang;
}

std::string text(const std::string &key) { return tr(key); }
std::string text(const std::string &key, const std::string &a) { return tr(key, {a}); }
std::string text(const std::string &key, const std::string &a, const std::string &b) { return tr(key, {a, b}); }

UpdateCheck check_updates(const std::string &version, const std::string &url) {
  std::string body;
  long status = 0;
  auto err = http::get(url, body, &status);
  return update_check(version, status, body, err);
}

Engine Engine::make(const std::string &data, const Device &d) {
  auto s = load_settings(dir(data));
  CoreOptions o;
  o.data = dir(data);
  o.answer = s.answer;
  o.method = s.method;
  o.device = d;
  o.mt_english = s.mt_english;
  o.mt_off = s.mt_off;
  o.dicts = s.dicts;
  o.card = s.card;
  o.ai = s.ai;
  o.study = s.study;
  o.peek = s.selection_peek;
  o.peek_grammar = s.selection_peek_grammar;
  o.sync = text::path_of(s.sync);
  o.translator.idle_bergamot = o.translator.idle_llm = std::chrono::minutes(s.keep_model);
  if (auto *r = std::getenv("LEXIPEEK_AI_REPLIES")) o.ai_replies = r;
  o.card.read = s.speech.on;
  o.card.read_forms = s.speech.forms;
  o.card.read_natural = s.speech.natural;
  auto core = std::make_shared<Core>(std::move(o));
  {
    std::lock_guard g(engines_mu);
    std::erase_if(engines, [](auto &w) { return w.expired(); });
    engines.push_back(core);
  }
  core->speaker().configure(s.speech);
  core->anki().configure(s.anki);  // on at launch, not only after a change in Settings
  return {core};
}

void Engine::configure(const std::string &data) const { core->configure(load_settings(dir(data))); }
Card Engine::lookup(const std::string &text, Source source) const { return core->lookup({text, source, ""}); }
Card Engine::lookup_as(const std::string &text, Source source, const std::string &lang, const std::string &answer) const {
  return core->lookup({text, source, answer, lang});
}
Translation Engine::translate(const Card &card, Method m, int tag) const { return core->translate(card, m, tag); }
Translation Engine::translate_into(const Card &card, int i, Method m, int tag) const { return core->translate_into(card, i, m, tag); }
int Engine::new_tag() {
  static std::atomic<int> n{0};
  return ++n;
}
SectionPage Engine::section(const Card &card, int entry, const std::string &key, int page) const { return core->section(card, entry, key, page); }
std::vector<Seen> Engine::recents(int n) const { return core->recents(n); }
bool Engine::toggle_saved(const Card &card, const std::string &translation) const { return core->toggle_saved(card, translation); }

AiState Engine::ask(const Card &card, ai::Ask a, const std::string &key) const {
  return ai_state(core->ask(card, a, key), load_settings(core->data()).ai);
}
NotesView Engine::notes(NotesTab tab, int page) const {
  auto v = notes_view(core->store(), tab, core->answer(), page);
  if (load_settings(core->data()).anki.on)
    for (auto &r : v.rows) r.anki = core->anki().sent(r.key);
  return v;
}
void Engine::anki_start(const std::string &key) const {
  core->anki().set_key(key);
  core->anki().start();
}
void Engine::anki_key(const std::string &key) const { core->anki().set_key(key); }
void Engine::anki_send_now() const { core->anki().send_now(); }
anki::Status Engine::anki_status() const { return core->anki().status(); }
anki::Check anki_check(const std::string &data, const std::string &key) {
  return anki::check(load_settings(dir(data)).anki, key, anki::default_transport());
}
bool Engine::saved(const Card &card) const { return core->store().is_saved(card.save_text) || core->store().is_saved(card.text); }
void Engine::remove_note(NotesTab tab, const std::string &text) const {
  if (lexipeek::remove_note(core->store(), tab, text).empty() && tab != NotesTab::history) core->speaker().forget(text);
}
void Engine::clear_history() const { core->store().clear_history(); }

std::string Engine::backup(const std::string &file) const {
  auto e = core->store().backup(text::path_of(file));
  return e.empty() ? tr("backup_done", {file}) : tr("failed", {e});
}

std::string Engine::restore(const std::string &file) const {
  auto r = core->store().restore(text::path_of(file));
  if (r.error == "not a backup") return tr("restore_bad");
  return r.error.empty() ? tr("restore_done", {digits(r.added)}) : tr("failed", {r.error});
}

// At launch: the dictionaries' indexes, langid, and the day's copy of the notes (<data>/backup, the last five). The sync
// folder is the shell's own call on its own thread (a stalled share would hold the indexes back).
void Engine::prepare() const {
  core->prepare();
  core->store().daily_backup(core->data() / "backup");
}
bool Engine::sync(bool force) const { return core->store().sync(force); }
SyncInfo Engine::sync_info() const { return core->store().sync_info(); }
std::string Engine::set_sync_folder(const std::string &data, const std::string &folder) const {
  auto e = core->store().set_folder(text::path_of(folder));
  if (!e.empty()) return tr("failed", {e});
  e = update_settings(dir(data), [&](Settings &s) { s.sync = folder; });
  return e.empty() ? "" : tr("failed", {e});
}
void Engine::name_device(const std::string &computer) const {
  if (core->store().own_name().empty() && !computer.empty()) core->store().set_name(computer);
}
void Engine::reload() const { core->reload(); }
std::string Engine::remove_dict(const std::string &data, const std::string &id) const {
  std::string err;
  core->without_files([&] { err = app::remove_dict(data, id); });
  return err;
}
Status Engine::remove(const std::string &data, const std::vector<std::string> &ids) const {
  Status s;
  core->without_files([&] { s = app::remove(data, ids); });
  return s;
}
void Engine::release() const { core->release(); }
MemoryView Engine::memory() const { return memory_view(core->memory()); }
void Engine::cancel(int tag) const { core->cancel(tag); }

// The language you learn: the pairs offered and those whose dictionary is there (the row and a choice read them).
static SettingsState with_pairs(const std::string &data, SettingsState st) {
  Packs p(dir(data), "");
  if (st.pairs.empty()) st.pairs = lexipeek::pairs(p.cached());
  if (st.installed_pairs.empty())
    for (auto &[id, sha] : p.installed())
      if (auto dash = id.find('-', 5); id.starts_with("dict-") && dash != std::string::npos) st.installed_pairs.push_back({id.substr(5, dash - 5), id.substr(dash + 1)});
  return st;
}

SettingsPage settings_page(const std::string &data, SettingsSection section, int tab, const SettingsState &state) {
  auto st = state;
  if (section == SettingsSection::languages && tab == 1) {
    Packs p(dir(data), "");
    if (st.methods.empty()) st.methods = method_infos(p.cached(), p.installed(), st.device);
    st = with_pairs(data, st);
  }
  if (section == SettingsSection::speech) {
    st.speech_built = speech::built(), st.speech_installed = speech::model_installed(dir(data));
    for (auto v : speech::own_voices(dir(data))) st.voices.push_back({v.id, v.lang, v.text, v.source});
  }
  return settings_view(section, tab, load_settings(dir(data)), st);
}

std::string toggle(const std::string &data, const std::string &key, bool on) {
  return update_settings(dir(data), [&](Settings &s) { settings_toggle(s, key, on); });
}

std::string pick_method(const std::string &data, Method m) {
  return update_settings(dir(data), [&](Settings &s) {
    s.mt_off = false, s.method = m;
    if (s.card.phrase_open == "ai") s.card.phrase_open = "offline";
  });
}
std::string pick_read(const std::string &data, bool forms) {
  return update_settings(dir(data), [&](Settings &s) { s.speech.forms = forms; });
}

std::string pick_ai(const std::string &data) {
  return update_settings(dir(data), [](Settings &s) {
    if (s.card.phrase_open == "offline") s.card.phrase_open = "ai";
  });
}
std::string finish_first_run(const std::string &data) { return update_settings(dir(data), [](Settings &s) { s.first_run = true; }); }
std::string set_answer(const std::string &data, const std::string &code) {
  return update_settings(dir(data), [&](Settings &s) { s.answer = code; });
}

std::string choose(const std::string &data, const std::string &key, int index, const SettingsState &state) {
  auto st = key == "study" ? with_pairs(data, state) : state;
  return update_settings(dir(data), [&](Settings &s) { settings_choose(s, key, index, st); });
}

std::string ai_provider(const std::string &data) { return load_settings(dir(data)).ai.provider; }

std::string ai_provider_title(const std::string &data) {
  auto *p = ai::provider(ai_provider(data));
  return !p ? "" : p->id == "custom" ? tr("ai_custom") : p->title;
}

std::string set_text(const std::string &data, const std::string &key, const std::string &value) {
  return update_settings(dir(data), [&](Settings &s) { settings_text(s, key, value); });
}

PromptEditor prompt_editor(const std::string &data, const std::string &id) { return lexipeek::prompt_editor(load_settings(dir(data)), id); }

std::string set_prompts(const std::string &data, const std::vector<std::string> &ids, const std::vector<std::string> &texts) {
  return update_settings(dir(data), [&](Settings &s) { settings_prompts(s, ids, texts); });
}

std::string reset_prompts(const std::string &data) {
  return update_settings(dir(data), [&](Settings &s) { s.ai.prompts.clear(); });
}

namespace {
ai::Transport transport() {
  auto *r = std::getenv("LEXIPEEK_AI_REPLIES");
  return r ? ai::file_transport(r) : ai::default_transport();
}
}  // namespace

AiModels ai_models(const std::string &data, const std::string &key) {
  auto s = load_settings(dir(data));
  auto m = ai::models(s.ai, key, transport());
  return {m.list, m.error.ok() ? "" : ai::error_text(m.error, s.ai)};
}

std::vector<std::string> model_titles(const std::vector<ai::Model> &list) { return ai::model_titles(list); }
std::vector<ai::Model> filter_models(const std::vector<ai::Model> &list, const std::string &filter, bool free_only) {
  return ai::filter_models(list, filter, free_only);
}

std::string ai_test(const std::string &data, const std::string &key) {
  auto s = load_settings(dir(data));
  auto lang = catalog_language(s.answer);
  ai::Query q{ai::Ask::quick, key, s.answer == "en" ? "Haus" : "house", 1, false, lang, s.answer == "en" ? "German" : "English"};
  auto recall = s.ai.recall;
  auto r = ai::ask(q, s.ai, recall, transport());
  if (recall != s.ai.recall) update_settings(dir(data), [&](Settings &disk) { disk.ai.recall = recall; });
  return r.ok() ? tr("ai_test_ok", {ai::brief(r.json)}) : ai::error_text(r, s.ai);
}

std::vector<std::string> answers(const std::string &data) { return answer_languages(Packs(dir(data)).cached()); }

PacksView packs(const std::string &data, const Device &d) {
  Packs p(dir(data), "");
  return packs_view(p.cached(), p.installed(), d, load_settings(dir(data)).method.value_or(Method::fast));
}

std::vector<std::string> missing_ids(const std::string &data, const std::string &from, const std::string &to, const Device &d) {
  Packs p(dir(data));
  return lexipeek::missing_ids(p.cached(), p.installed(), {from, to}, load_settings(dir(data)).method.value_or(Method::fast), d);
}

std::string refresh(const std::string &data) { return Packs(dir(data)).fetch().error; }

FirstRunView first_run(const std::string &data, const FirstRunState &s, const Device &d) {
  Packs p(dir(data));
  auto v = first_run_view(p.cached(), p.installed(), s, load_settings(dir(data)).method.value_or(Method::fast), d);
  v.step_text = tr("fr_step", {digits(v.number), digits(v.steps)});
  return v;
}

bool has_pair(const std::string &data) {
  Packs p(dir(data));
  return lexipeek::has_pair(p.cached(), p.installed());
}

bool first_run_at_launch(const std::string &data, bool trusted) {
  return lexipeek::first_run_at_launch(has_pair(data), trusted, load_settings(dir(data)).first_run);
}

Status download_speech(const std::string &data, const Download &dl) {
  *dl.total = speech::model_bytes();
  return speech::download_model(dir(data), [&](std::int64_t done, std::int64_t) { *dl.done = done; }, [&] { return dl.stop->load(); });
}

MemoryView Engine::speech_memory() const {
  auto &s = core->speaker();
  auto until = s.until();
  long long left = until == std::chrono::steady_clock::time_point::max()
                       ? -1
                       : std::chrono::duration_cast<std::chrono::seconds>(until - std::chrono::steady_clock::now()).count();
  return speech_memory_view(s.held(), left < 0 && until != std::chrono::steady_clock::time_point::max() ? 0 : left);
}
void Engine::release_speech() const { core->speaker().release(); }

void Engine::remove_speech() const {
  core->speaker().release();
  speech::remove_model(core->data());
}
std::string Engine::add_voice(const std::string &wav, const std::string &text, const std::string &lang) const {
  return core->speaker().add_voice(wav, text, lang);
}
void Engine::remove_voice(const std::string &id) const { core->speaker().remove_voice(id); }
std::vector<std::string> speech_languages() { return speech::languages(); }

Status install(const std::string &data, const std::vector<std::string> &ids, const Download &dl) {
  Packs p(dir(data));
  p.closing([d = dir(data)](const std::function<void()> &f) { without_files(d, f); });
  auto m = p.cached();
  auto size = [&](const std::string &id) {
    for (auto &c : m.components)
      if (c.id == id) return c.size;
    return std::int64_t{0};
  };
  std::int64_t total = 0, base = 0;
  for (auto &id : ids) total += size(id);
  *dl.total = total;
  for (auto &id : ids) {
    auto s = p.install(id, [&](std::int64_t done, std::int64_t) { *dl.done = base + done; }, [&] { return dl.stop->load(); });
    if (!s.ok()) return s;
    base += size(id);
  }
  return {};
}

Status remove(const std::string &data, const std::vector<std::string> &ids) {
  Packs p(dir(data));
  for (auto &id : ids)
    if (auto s = p.remove(id); !s.ok()) return s;
  return {};
}

DictsView dictionaries(const std::string &data) { return dicts_view(dir(data)); }

namespace {
template <class F>
void edit(const std::string &data, F f) {
  update_settings(dir(data), [&](Settings &s) { f(s.dicts); });
}

std::vector<std::string> shown(const std::string &data) {
  std::vector<std::string> ids;
  for (auto &r : dicts_view(dir(data)).rows) ids.push_back(r.id);
  return ids;
}
}  // namespace

void set_dict_on(const std::string &data, const std::string &id, bool on) {
  edit(data, [&](DictSettings &d) { lexipeek::set_dict_on(d, id, on); });
}

void move_dict(const std::string &data, const std::string &id, int by) {
  auto ids = shown(data);
  edit(data, [&](DictSettings &d) { lexipeek::move_dict(d, ids, id, by); });
}

void move_dict_to(const std::string &data, const std::string &id, int index) {
  auto ids = shown(data);
  edit(data, [&](DictSettings &d) { lexipeek::move_dict_to(d, ids, id, index); });
}

std::string add_folder(const std::string &data, const std::string &path) {
  std::string err, note;
  edit(data, [&](DictSettings &d) { err = lexipeek::add_folder(d, path, note); });
  return err.empty() ? note : err;
}

void remove_folder(const std::string &data, const std::string &path) {
  edit(data, [&](DictSettings &d) { lexipeek::remove_folder(d, path); });
}

std::string remove_dict(const std::string &data, const std::string &id) {
  std::string err;
  edit(data, [&](DictSettings &d) { err = lexipeek::remove_dict(dir(data), d, id); });
  return err;
}

Imported import_dicts(const std::string &data, const std::vector<std::string> &files) {
  std::vector<std::filesystem::path> paths;
  for (auto &f : files) paths.push_back(text::path_of(f));
  return lexipeek::import_dicts(paths, own_dir(dir(data)));
}

std::string imported_text(const Imported &r) {
  if (!r.error.empty()) return r.error;
  auto list = [](const std::vector<std::string> &v) { return text::join(v); };
  std::string out;
  if (!r.added.empty()) out += tr("added_x", {list(r.added)});
  if (!r.already.empty()) out += std::string(out.empty() ? "" : " ") + tr("already_x", {list(r.already)});
  return out;
}

CatalogList catalog(const std::string &data) {
  auto *listings = std::getenv("LEXIPEEK_CATALOG");  // NOLINT(concurrency-mt-unsafe)
  return fetch_catalog(load_settings(dir(data)).dicts, listings ? listings : "");
}

CatalogView catalog_view(const std::string &data, const CatalogList &list, const std::string &filter) {
  auto s = load_settings(dir(data));
  return lexipeek::catalog_view(list, s.dicts, s.answer, filter, present_names(dir(data)));
}

void set_source_on(const std::string &data, const std::string &id, bool on) {
  edit(data, [&](DictSettings &d) { lexipeek::set_source_on(d, id, on); });
}

Imported download_dict(const std::string &data, const CatalogList &list, int item, const Download &dl) {
  if (item < 0 || item >= static_cast<int>(list.items.size())) return {{}, {}, tr("no_dict")};
  auto &it = list.items[static_cast<size_t>(item)];
  *dl.total = it.size;
  return lexipeek::download_dict(
      dir(data), it, [&](std::int64_t done, std::int64_t total) { *dl.done = done, *dl.total = total; }, [&] { return dl.stop->load(); });
}

HotkeyStep hotkey_step(bool card_open, bool read, const std::string &text, const std::string &shown) {
  if (card_open && (!read || text == shown)) return HotkeyStep::close;
  return read ? HotkeyStep::show : HotkeyStep::type;
}

std::string hotkey_label(const Hotkey &h) {
  if (ui_platform() == "mac")
    return std::string(h.control ? "⌃" : "") + (h.option ? "⌥" : "") + (h.shift ? "⇧" : "") + (h.command ? "⌘" : "") + h.key;
  std::string s;
  // Windows' own order: Win+Ctrl+Alt+Shift+D (Linux: Super+…).
  for (auto [on, key] : {std::pair{h.command, "key_win"}, {h.control, "key_ctrl"}, {h.option, "key_alt"}, {h.shift, "key_shift"}})
    if (on) s += tr(key) + "+";
  return s + h.key;
}

Link link(const std::string &url) {
  Link l;
  auto lower = text::lower(url);
  if (!lower.starts_with("lexipeek://")) return l;
  auto rest = url.substr(11);
  auto q = rest.find('?');
  auto host = text::lower(rest.substr(0, std::min(q, rest.find('/'))));
  if (host == "input") return l.input = true, l;
  if (host != "lookup" || q == std::string::npos) return l;
  // The text item, percent-decoded ("+" stays a plus, as the system's URL parser has it).
  auto query = rest.substr(q + 1);
  for (size_t at = 0; at <= query.size();) {
    auto end = std::min(query.find('&', at), query.size());
    auto item = query.substr(at, end - at);
    if (item.starts_with("text=")) {
      std::string t;
      for (size_t i = 5; i < item.size(); ++i) {
        if (item[i] == '%' && i + 2 < item.size() && std::isxdigit(static_cast<unsigned char>(item[i + 1])) &&
            std::isxdigit(static_cast<unsigned char>(item[i + 2])))
          t += static_cast<char>(std::stoi(item.substr(i + 1, 2), nullptr, 16)), i += 2;
        else t += item[i];
      }
      l.text = text::trim(t);
      l.lookup = !l.text.empty();
      return l;
    }
    at = end + 1;
  }
  return l;
}

std::string menu_line(const std::string &text) {
  auto line = text;
  std::replace_if(line.begin(), line.end(), [](char c) { return c == '\n' || c == '\r'; }, ' ');
  // At most 40 characters (code points), the 40th an ellipsis.
  size_t n = 0, at = 0;
  for (size_t i = 0; i < line.size(); ++i)
    if ((static_cast<unsigned char>(line[i]) & 0xC0) != 0x80 && ++n == 40) at = i;
  if (n <= 40) return line;
  return text::trim(line.substr(0, at)) + "…";
}

namespace {
std::string today() {
  return text::local_day(std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::system_clock::now().time_since_epoch()).count());
}
}  // namespace

std::string backup_file() { return "lexipeek-backup-" + today() + ".db"; }

}  // namespace lexipeek::app
