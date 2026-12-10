// Core: request → card (as InkPeek's CardActivity, DictionaryPage, LangId.source), then its translation.
#include <algorithm>
#include <chrono>
#include <future>
#include <map>
#include <mutex>
#include <set>
#include "ai/ai.hpp"
#include "dict/library.hpp"
#include "lexipeek/anki.hpp"
#include "lexipeek/core.hpp"
#include "lexipeek/dicts.hpp"
#include "lexipeek/settings.hpp"
#include "lexipeek/speech.hpp"
#include "lexipeek/study.hpp"
#include "lexipeek/l10n.hpp"
#include "lexipeek/views.hpp"
#include "mt/text.hpp"
#include "text/text.hpp"

namespace lexipeek {

namespace {

size_t word_count(const std::string &s) {
  static const text::Regex words("\\S+");
  return words.all(s).size();
}

Card::Kind kind_of(const std::string &s) {
  static const text::Regex ends("[.!?…]\\s+\\p{Lu}|[。！？]\\s*\\S");
  auto words = word_count(s);
  if (words == 1) return Card::Kind::word;
  return words <= 8 && ends.all(s).empty() ? Card::Kind::phrase : Card::Kind::passage;
}

// InkPeek's names of the model kinds in its answers' model field.
const char *answer_model(Method m) { return m == Method::fast ? "bergamot" : m == Method::direct ? "opus" : "llm"; }

dict::Own own(const std::filesystem::path &data, const DictSettings &s) {
  dict::Own o{{data / "dicts-own"}, s.off, s.order};
  for (auto &f : s.folders) o.roots.push_back(text::path_of(f));
  return o;
}

}  // namespace

std::int64_t answer_version(const Manifest &m, const std::map<std::string, std::string> &installed, const std::string &from,
                            const std::string &to, Method method) {
  auto sha = [&](const std::string &id) {
    auto i = installed.find(id);
    return i == installed.end() ? std::string() : i->second;
  };
  std::string key;
  if (method == Method::fast) {
    for (auto &[a, b] : mt::steps(from, to)) key += (key.empty() ? "" : ", ") + sha("model-" + a + "-" + b);
  } else if (auto c = covering(m, method == Method::direct ? "opus" : "llm", from, to)) {
    key = sha(c->id);
  }
  return text::java_hash(key);
}

// The name of a dictionary in the card: a pack's "InkPeek · de → ru", another's own name.
static std::string dict_title(const dict::StarDict &d) { return !d.pack() ? d.name() : "InkPeek · " + d.book() + " → " + d.answer(); }

struct Core::Impl {
  CoreOptions o;
  std::unique_ptr<Translator> tr;
  std::unique_ptr<dict::Library> lib;
  std::unique_ptr<Store> store;
  std::unique_ptr<speech::Speaker> speaker;
  std::mutex mu;  // the library is not thread-safe: one lookup at a time
  std::mutex opt_mu;
  std::size_t gen = 0;  // the library's generation: a reload or new own dictionaries stop a prepare() going on  // the options too (written under both): translate() and ask() read them without waiting for a lookup
  std::mutex answer_mu;  // the answer language for Notes, never waiting for a lookup or prepare()
  std::string notes_answer;
  ai::Transport transport;
  std::unique_ptr<anki::Sender> anki;  // last: its thread reads the store
  struct Peeked {
    std::string text, to;
    std::int64_t ver = 0;
    Method method = Method::fast;
    Translation t;
  };
  std::mutex peek_mu;
  std::optional<Peeked> peeked;  // the last peek's translation (spec M12)
  // The last peek's AI answer, done or on its way: a card asking the same waits for it instead of asking again.
  struct PeekAsk {
    std::string text, lang, model;
    ai::Ask ask = ai::Ask::quick;
    std::int64_t ver = 0;
    std::shared_ptr<std::promise<ai::Answer>> asking;  // the peek's, until its ask() takes it (dropped: the cards ask)
    std::shared_future<ai::Answer> answer;
  };
  std::optional<PeekAsk> peek_ask;

  // The text's language among the packs' book languages into answer (InkPeek's LangId.source): (lang, other). self:
  // the answer language is a candidate too (languages you learn), told by its packs into others.
  std::pair<std::string, std::string> source(const std::string &txt, const std::string &answer, bool self = false) {
    std::vector<std::string> books;
    for (auto *d : lib->all())
      if (d->answer() == answer && !d->book().empty() && std::find(books.begin(), books.end(), d->book()) == books.end())
        books.push_back(d->book());
    auto all = lib->all();
    if (self && std::any_of(all.begin(), all.end(), [&](auto *d) { return d->pack() && d->book() == answer; })) books.push_back(answer);
    if (books.empty()) return {"", ""};
    auto guess = tr->langid(txt, 5);
    std::optional<Language> top;
    if (!guess.empty()) top = guess.front();
    // When fastText is unsure (a word or two): how many words each book language's dictionary knows, forms included.
    static const text::Regex word("\\p{L}[\\p{L}'’-]*");
    std::vector<std::string> words;
    for (auto &m : word.all(txt))
      if (std::find(words.begin(), words.end(), m.groups[0]) == words.end() && words.size() < 40) words.push_back(m.groups[0]);
    std::map<std::string, size_t> known;
    for (auto &b : books)
      for (auto &w : words) known[b] += lib->knows(b, b == answer ? "" : answer, w);
    std::optional<std::pair<std::string, size_t>> best;
    for (auto &b : books)
      if (!best || known[b] > best->second) best = std::make_pair(b, known[b]);
    auto in = [&](const std::string &x) { return std::find(books.begin(), books.end(), x) != books.end(); };
    if (top && top->p >= 0.5f && in(top->code)) return {top->code, ""};
    // fastText is sure it is a language without a pack: said so, unless a book dictionary knows nearly every word.
    if (top && top->p >= 0.5f && (!best || static_cast<double>(best->second) < static_cast<double>(words.size()) * 0.8)) return {"", top->code};
    if (best && best->second > 0) return {best->first, ""};
    if (top && in(top->code)) return {top->code, ""};
    return {"", top ? top->code : ""};
  }

  // The methods for from → to (a model this machine cannot run first, then a missing one) and the one to use: the
  // setting when it can, else the first available.
  std::pair<std::vector<MethodState>, std::optional<Method>> methods(const std::string &from, const std::string &to) {
    auto manifest = Packs(o.data, "").cached();
    std::vector<MethodState> out;
    for (auto m : {Method::fast, Method::direct, Method::llm}) {
      MethodState s{m, method_title(m), false, ""};
      if (m != Method::fast && o.device)
        if (auto comp = covering(manifest, m == Method::direct ? "opus" : "llm", from, to)) s.reason = cannot(*comp, *o.device);
      if (s.reason.empty()) s.reason = tr->why_not(from, to, m);
      s.available = s.reason.empty();
      out.push_back(s);
    }
    std::optional<Method> pick;
    for (auto &s : out)
      if (s.available && (!pick || (o.method && s.method == *o.method))) pick = s.method;
    return {out, pick};
  }

  // The card's text from → to, kept as InkPeek's offline answers (section offline-<from>, ver by the models' sha256):
  // an updated model translates again.
  Translation run(const Card &card, const std::string &from, const std::string &to, Method method, int tag) {
    auto section = "offline-" + from;
    auto &src = card.title.empty() ? card.text : card.title;  // kept under the text
    Packs packs(o.data, "");
    auto manifest = packs.cached();
    auto installed = packs.installed();
    auto ver = answer_version(manifest, installed, from, to, method);
    bool keep = card.source != Source::cli && card.source != Source::peek && card.prefs.history;  // History off: nothing is written
    bool pivot = method == Method::fast && mt::steps(from, to).size() > 1;
    bool show = false;
    {
      std::lock_guard g(opt_mu);
      show = o.mt_english;
    }
    // The English in between is the text's translation into English, kept as such (InkPeek's OfflineTranslation).
    auto en_ver = pivot ? answer_version(manifest, installed, from, "en", Method::fast) : 0;
    std::string en;
    if (pivot)
      if (auto a = store->answer(card.text, "en", section, en_ver)) en = mt::unlead_lines(src, *a);
    auto keep_english = [&](const std::string &e) {
      en = e;
      if (keep) store->put_answer(card.text, "en", section, en_ver, answer_model(Method::fast), e);
    };
    Translation t;
    std::optional<Translation> peek;
    {
      std::lock_guard g(peek_mu);
      if (peeked && peeked->text == card.text && peeked->to == to && peeked->ver == ver && peeked->method == method) peek = peeked->t;
    }
    if (auto a = store->answer(card.text, to, section, ver)) {
      t = {mt::unlead_lines(src, *a), "", method_title(method), ""};  // kept by an older build: its ", " too
      t.kept = true;
    } else if (peek) {
      t = *peek;
      if (keep) store->put_answer(card.text, to, section, ver, answer_model(method), t.text);
      if (pivot && !t.english.empty()) keep_english(t.english);
    } else {
      auto start = std::chrono::steady_clock::now();
      t = tr->translate(from, to, src, method, tag);
      t.ms = std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - start).count();
      if (t.ok() && keep) store->put_answer(card.text, to, section, ver, answer_model(method), t.text);
      if (t.ok() && pivot && !t.english.empty()) keep_english(t.english);
      if (t.ok() && card.source == Source::peek) {
        std::lock_guard g(peek_mu);
        peeked = Peeked{card.text, to, ver, method, t};
      }
    }
    // Kept before the setting was on: only the English step now.
    if (pivot && show && en.empty() && t.ok())
      if (auto e = tr->translate(from, "en", src, Method::fast, tag); e.ok()) keep_english(e.text);
    t.english = pivot && show ? en : "";
    return t;
  }
};

Core::Core(CoreOptions o) : impl_(std::make_unique<Impl>()) {
  o.translator.data = o.data;
  impl_->tr = std::make_unique<Translator>(o.translator);
  impl_->lib = std::make_unique<dict::Library>(o.data / "dicts", o.data / "index", own(o.data, o.dicts));
  impl_->store = std::make_unique<Store>(StoreOptions{o.data, o.sync, {}, {}});
  impl_->speaker = std::make_unique<speech::Speaker>(o.data);
  impl_->notes_answer = o.answer;
  impl_->transport = o.ai_replies.empty() ? ai::default_transport() : ai::file_transport(o.ai_replies);
  // A note's reading for Anki: the text in its language (as the card finds it), by Read aloud's voices.
  anki::Reader reader{[i = impl_.get()](const anki::Note &n) {
                        std::string lang;
                        {
                          std::lock_guard g(i->mu);
                          lang = i->source(n.text, n.lang).first;
                        }
                        return lang.empty() ? speech::Made{} : i->speaker->make_now({n.text, lang});
                      },
                      [i = impl_.get(), d = o.data] { return speech::built() && speech::model_installed(d) && i->speaker->natural(); }};
  impl_->anki = std::make_unique<anki::Sender>(*impl_->store, o.data, anki::default_transport(), reader);
  impl_->o = std::move(o);
}

Core::~Core() = default;

void Core::configure(const Settings &s, const std::optional<Device> &device) {
  std::lock_guard g(impl_->mu);
  std::lock_guard o(impl_->opt_mu);
  impl_->o.answer = s.answer;
  std::lock_guard a(impl_->answer_mu);
  impl_->notes_answer = s.answer;
  impl_->o.method = s.method;
  impl_->o.mt_english = s.mt_english;
  impl_->o.mt_off = s.mt_off;
  impl_->tr->set_idle(std::chrono::minutes(s.keep_model));
  impl_->o.dicts = s.dicts;
  impl_->lib->configure(own(impl_->o.data, s.dicts));
  impl_->gen++;
  impl_->o.card = s.card;
  impl_->o.card.read = s.speech.on;
  impl_->o.card.read_forms = s.speech.forms;
  impl_->o.card.read_natural = s.speech.natural;
  impl_->speaker->configure(s.speech);
  impl_->anki->configure(s.anki);
  impl_->o.ai = s.ai;
  impl_->o.study = s.study;
  impl_->o.peek = s.selection_peek;
  impl_->o.peek_grammar = s.selection_peek_grammar;
  if (device) impl_->o.device = device;
}

Card Core::lookup(const Request &r) {
  std::lock_guard g(impl_->mu);
  auto scan = impl_->lib->hold();
  Card c;
  c.source = r.source;
  c.prefs = impl_->o.card;
  if (auto &a = impl_->o.ai; ai::provider(a.provider)) {
    c.ai = {a.translate && ai::module_on(ai::Ask::quick, a), ai::module_on(ai::Ask::analysis, a), ai::module_on(ai::Ask::context, a),
            a.prefetch, ai::method_title(a), ai::provider(a.provider)->key};
  }
  c.answer = r.answer.empty() ? impl_->o.answer : r.answer;
  auto raw = mt::trim_space(text::plain_spaces(text::valid_utf8(r.text)));
  if (raw.empty()) return c;
  // A word loses its edge punctuation; a phrase is shown and translated as selected, looked up without stray quotes.
  if (auto word = text::clean_query(raw); word_count(word) == 1) c.kind = Card::Kind::word, c.text = c.title = word;
  else c.text = text::clean_phrase(raw), c.kind = kind_of(c.text), c.title = text::spaced(raw);
  if (c.text.empty()) return c.kind = Card::Kind::empty, c;
  auto &lib = *impl_->lib;
  auto all = lib.all();
  c.no_packs = std::none_of(all.begin(), all.end(), [](auto *d) { return d->pack(); });
  try {
    std::tie(c.lang, c.other) = impl_->source(c.text, c.answer);
    // A text in the answer language itself: no pack translates it, the card says so.
    if (c.lang.empty() && c.other == c.answer) c.lang = c.answer, c.other.clear();
    if (!r.lang.empty()) c.lang = r.lang, c.other.clear();
    // Languages you learn (InkPeek's Prefs.studyOf): their packs answer → X installed, the text in the answer language.
    if (r.lang.empty()) {
      auto stored = impl_->o.study.find(c.answer);
      std::vector<LangPair> have;
      for (auto *d : lib.all())  // again: source() may have scanned the folders anew
        if (d->pack()) have.push_back({d->book(), d->answer()});
      auto langs = stored == impl_->o.study.end() ? std::vector<std::string>{} : study_effective(stored->second, c.answer, have);
      if (!langs.empty() && c.lang != c.answer && impl_->source(c.text, c.answer, true).first == c.answer) c.lang = c.answer, c.other.clear();
      if (c.lang == c.answer)
        for (auto &x : langs) c.study.push_back({x});
    }
    // "die Konjugation": an article and its noun — the pack's header of the second word starts so → the noun's card.
    static const text::Regex word_re("\\S+");
    if (auto words = word_re.all(c.text); c.kind == Card::Kind::phrase && c.study.empty() && !c.lang.empty() && words.size() == 2) {
      auto noun = text::clean_query(words[1].groups[0]);
      auto heads = lib.heads(noun, c.answer, c.lang);
      if (!heads.empty() && text::lower(heads.front().header()).starts_with(text::lower(text::clean_query(words[0].groups[0]) + " " + noun)))
        c.kind = Card::Kind::word, c.text = c.title = noun;
    }
    // "you—resentful", no entry for the whole: the headword with spaces ("half asleep"), else word by word.
    if (c.kind == Card::Kind::word)
      if (auto d = lib.dashed(c.text, c.answer, c.lang)) {
        if (d->empty()) c.kind = Card::Kind::phrase, c.title = text::spaced(raw);
        else c.text = c.title = *d;
      }
    // One entry per dictionary (InkPeek's DictionaryPage): its first line, its articles, its first headword's sections.
    // reading: the hit this line shows (the first by default); the article has every hit, that one first.
    auto add_entry = [&](dict::StarDict *d, std::vector<dict::Hit> hits, size_t reading = 0) {
      if (reading) std::rotate(hits.begin(), hits.begin() + static_cast<long>(reading), hits.begin() + static_cast<long>(reading) + 1);
      Entry e;
      e.dictionary = dict_title(*d);
      e.id = d->id();
      e.word = hits.front().word;
      // A pack's first line, another dictionary's "word — its first meaning" (InkPeek's DictionaryPage.line).
      auto first = dict::head(hits.front());
      e.line = first ? first->line : e.word;
      for (auto &h : hits) {
        bool other = text::lower(h.word) != text::lower(c.text);
        e.article += (other ? "<b>" + text::escape(h.word) + "</b><br>" : "") + h.html;
        if (!d->pack()) continue;
        Article a{h.word, dict::head_line(h.html).value_or(h.word), {}};
        for (auto &x : dict::senses(h.html)) a.senses.push_back({x.text, x.examples});
        e.articles.push_back(a);
      }
      if (auto x = d->related(e.word)) e.related = {x->rel, x->syn, x->ant, x->expr, x->ipa, x->origin, x->forms};
      c.entries.push_back(e);
    };
    auto gloss_of = [](const dict::GlossLine &gl) {
      return Gloss{gl.word, gl.head ? gl.head->word : gl.word, gl.head ? gl.head->meaning() : "", gl.head ? gl.head->header() : ""};
    };
    if (c.kind == Card::Kind::word && !c.study.empty()) {
      auto heads = lib.heads(c.text, c.answer, c.lang);
      if (!heads.empty()) {
        c.header = heads.front().header();
        if (text::lower(heads.front().word) != text::lower(c.text)) c.base = heads.front().word;
        c.rank = lib.rank(heads.front().word, heads.front().book);
        c.save_text = heads.front().word;
      }
      // A block per language: the pack answer → X's entry, then its first meaning's words with their own header and rank.
      for (auto &l : c.study) {
        auto found = lib.pack_lookup(c.text, c.answer, l.lang);
        if (found.empty()) continue;
        l.entry = static_cast<int>(c.entries.size());
        add_entry(found.front().first, found.front().second);
        auto first = dict::head(found.front().second.front());
        for (auto &w : study_words(first ? first->meaning() : "")) {
          std::optional<dict::Head> h;
          for (auto &x : lib.heads(w, c.answer, l.lang))
            if (x.book == l.lang) {
              h = x;
              break;
            }
          l.words.push_back({w, h ? h->word : w, "", h ? h->header() : "", h ? lib.rank(h->word, l.lang) : 0});
        }
      }
      if (c.study.front().entry >= 0) c.save_line = c.entries[static_cast<size_t>(c.study.front().entry)].line;
    } else if (!c.study.empty()) {
      const size_t limit = 60;
      for (auto &l : c.study)
        for (auto &gl : lib.gloss(c.text, l.lang, limit, c.answer)) l.gloss.push_back(gloss_of(gl));
      c.more = std::max(0, static_cast<int>(dict::gloss_words(c.text)) - static_cast<int>(c.study.front().gloss.size()));
    } else if (c.kind == Card::Kind::word) {
      auto heads = lib.heads(c.text, c.answer, c.lang);
      if (!heads.empty()) {
        c.header = heads.front().header();
        if (text::lower(heads.front().word) != text::lower(c.text)) c.base = heads.front().word;
        c.rank = lib.rank(heads.front().word, heads.front().book);
        c.save_text = heads.front().word, c.save_line = heads.front().line;
        if (c.lang.empty()) c.lang = heads.front().book;
      }
      // A capitalised word: each dictionary's first entry, then its lower-case headword as a line of its own (InkPeek's readings).
      for (auto &[d, hits] : lib.lookup(c.text, c.answer, c.lang)) {
        auto first = c.entries.size();
        for (auto &line : dict::readings(hits, c.text)) {
          add_entry(d, hits, static_cast<size_t>(std::find_if(hits.begin(), hits.end(), [&](auto &h) { return h.word == line.word && h.html == line.html; }) - hits.begin()));
          c.entries.back().reading = c.entries.size() - 1 > first;
        }
      }
    } else if (!c.lang.empty()) {
      const size_t limit = 60;
      for (auto &gl : lib.gloss(c.text, c.answer, limit, c.lang)) c.gloss.push_back(gloss_of(gl));
      c.more = std::max(0, static_cast<int>(dict::gloss_words(c.text)) - static_cast<int>(c.gloss.size()));  // parts of a hyphenated word add rows
      for (auto &[f, h] : lib.separable(c.text, c.answer))
        c.separable.push_back({f.form + " … " + f.particle, f.verb, h ? h->meaning() : "", h ? h->header() : ""});
    }
  } catch (const std::exception &e) {
    c.error = e.what();
  }
  // Every card counts as a look (history.seen), not the CLI's.
  auto add = [](std::vector<std::string> &xs, const std::string &x) {
    if (!x.empty() && std::find(xs.begin(), xs.end(), x) == xs.end()) xs.push_back(x);
  };
  for (auto *d : lib.all())
    if (d->pack()) {
      add(c.answers, d->answer());
      if (d->answer() == c.answer) add(c.books, d->book());
    }
  // A text again in another language (the badge's menu) is not another look.
  if (r.source != Source::cli && r.source != Source::peek && c.prefs.history && r.lang.empty() && r.answer.empty() && c.error.empty()) {
    auto kind = c.kind == Card::Kind::word ? "word" : "phrase";
    // Languages you learn: the first one's line (its translation for a phrase: Notes find it under its language).
    if (!c.study.empty()) impl_->store->seen(c.text, kind, c.study.front().lang, c.save_line, c.base);
    else impl_->store->seen(c.text, kind, c.answer, c.entries.empty() ? "" : c.entries.front().line, c.base);
  }
  c.looks = impl_->store->looks(c.base.empty() ? c.text : c.base);
  if (c.save_text.empty()) c.save_text = c.text, c.save_kind = c.kind == Card::Kind::word ? "word" : "phrase";
  if (c.save_kind.empty()) c.save_kind = "word";
  c.saved = impl_->store->is_saved(c.save_text) || impl_->store->is_saved(c.text);
  c.answer_name = language_name(c.answer);
  if (!c.other.empty()) c.other_name = language_name(c.other);
  c.mt_off = impl_->o.mt_off;
  if (!c.mt_off)
    for (auto &l : c.study) {
      auto [ms, pick] = impl_->methods(c.answer, l.lang);
      l.has_method = pick.has_value(), l.method = pick.value_or(Method::fast);
      if (!pick) l.reason = ms.front().reason;
      for (auto &m : ms)
        if (m.available) l.can.push_back(m.method);
      // The card's method menu: the first language's methods, available when any language has it.
      if (c.methods.empty()) c.methods = ms;
      else
        for (auto &m : c.methods)
          for (auto &o : ms)
            if (o.method == m.method && o.available) m.available = true, m.reason.clear();
    }
  if (c.lang.empty() || c.lang == c.answer || c.mt_off) return c;
  std::tie(c.methods, c.method) = impl_->methods(c.lang, c.answer);
  return c;
}

// What the card asks AI for the text (its query, answers kept under its text).
static ai::Query ai_query(const Card &card, ai::Ask a, const std::string &key) {
  static const text::Regex words("\\S+");
  auto &asked = card.title.empty() ? card.text : card.title;
  ai::Query q{a, key, asked, static_cast<int>(words.all(asked).size()), card.kind == Card::Kind::passage,
              catalog_language(card.answer), card.lang.empty() ? "" : catalog_language(card.lang)};
  for (auto &l : card.study) q.study.push_back(catalog_language(l.lang));
  q.stored = card.text;
  return q;
}

// A word's line with its card's header first ("das Haus (Hauses, pl. Häuser) — дом"); too long, the header's forms
// in brackets give way ("finden (…) сильн. — находить"), then the header: the translation stays whole.
static std::string with_header(const Card &c, const std::string &line) {
  constexpr size_t most = 48;  // characters: about the 320 points the shells give the line
  auto chars = [](const std::string &x) { return static_cast<size_t>(std::count_if(x.begin(), x.end(), [](char ch) { return (ch & 0xC0) != 0x80; })); };
  auto title = card_view(c, first_state(c)).title;
  if (title == c.text && c.base.empty()) return line;
  auto from = c.base.empty() ? std::string() : c.text + ": ";
  if (auto full = from + title + " — " + line; chars(full) <= most) return full;
  if (auto b = title.find(" ("); b != std::string::npos) {
    int depth = 0;
    for (auto i = b + 1; i < title.size(); i++) {
      depth += title[i] == '(' ? 1 : title[i] == ')' ? -1 : 0;
      if (depth) continue;
      if (auto brief = from + title.substr(0, b) + " (…)" + title.substr(i + 1) + " — " + line; chars(brief) <= most) return brief;
      break;
    }
  }
  return line;
}

Peek Core::peek(const std::string &text, const std::string &key) {
  std::string mode;
  bool grammar = false;
  AiSettings s;
  {
    std::lock_guard g(impl_->opt_mu);
    mode = impl_->o.peek;
    grammar = impl_->o.peek_grammar;
    s = impl_->o.ai;
  }
  Peek p;
  if (mode != "words" && mode != "phrases") return p;
  p.card = lookup({text, Source::peek});
  auto &c = p.card;
  if (!c.error.empty() || c.lang.empty() || c.lang == c.answer) return p;
  if (c.kind == Card::Kind::word && !c.entries.empty()) p.line = dict::first_translation(c.entries.front().line);
  if (!p.line.empty() && grammar) p.line = with_header(c, p.line);
  if (!p.line.empty() || mode != "phrases") return p;
  if (c.kind == Card::Kind::passage) {
    auto all = mt::sentences(c.title.empty() ? c.text : c.title);
    if (std::count_if(all.begin(), all.end(), [](auto &x) { return !x.empty(); }) != 1) return p;
  }
  // What its card opens on, decided as the card decides it (the shell's key as the card's): AI or offline translation.
  auto opened = c;
  opened.ai.no_key = c.ai.key && key.empty();
  auto asks = card_asks(opened, first_state(opened));
  if (!asks.empty() && asks.front() == ai::Ask::quick) {
    auto q = ai_query(c, ai::Ask::quick, key);
    auto asking = std::make_shared<std::promise<ai::Answer>>();
    std::lock_guard g(impl_->peek_mu);
    impl_->peek_ask = Impl::PeekAsk{c.text, q.lang, ai::model(s), ai::Ask::quick, ai::version(ai::Ask::quick, s, q.study), asking, asking->get_future().share()};
    p.ask = true;
    return p;
  }
  if (c.mt_off || !c.method) return p;
  p.translate = true;
  return p;
}

Translation Core::translate(const Card &card, std::optional<Method> m, int tag) {
  auto method = m ? m : card.method;
  if (card.lang == card.answer && !card.lang.empty()) return {card.title.empty() ? card.text : card.title, "", "", ""};
  if (!method || card.lang.empty()) return {"", "", "", tr("mt_none")};
  return impl_->run(card, card.lang, card.answer, *method, tag);
}

Translation Core::translate_into(const Card &card, int i, std::optional<Method> m, int tag) {
  if (i < 0 || i >= static_cast<int>(card.study.size())) return {"", "", "", tr("mt_none")};
  auto &l = card.study[static_cast<size_t>(i)];
  if (!l.has_method) return {"", "", "", l.reason.empty() ? tr("mt_none") : l.reason};
  bool has = m && std::find(l.can.begin(), l.can.end(), *m) != l.can.end();
  return impl_->run(card, card.answer, l.lang, has ? *m : l.method, tag);
}

ai::Answer Core::ask(const Card &card, ai::Ask a, const std::string &key, const std::function<bool()> &wanted) {
  AiSettings s;
  {
    std::lock_guard g(impl_->opt_mu);
    s = impl_->o.ai;
  }
  auto q = ai_query(card, a, key);
  auto recall = s.recall;
  // The last peek's answer to the same (spec M12): the peek asks it, a card takes it, done or on its way.
  std::shared_ptr<std::promise<ai::Answer>> mine;
  std::optional<std::shared_future<ai::Answer>> peek;
  {
    std::lock_guard g(impl_->peek_mu);
    auto &pa = impl_->peek_ask;
    if (pa && pa->text == card.text && pa->lang == q.lang && pa->ask == a && pa->ver == ai::version(a, s, q.study) && pa->model == ai::model(s)) {
      if (card.source == Source::peek) mine = std::move(pa->asking);
      else peek = pa->answer;
    }
  }
  ai::Answer r;
  if (card.source == Source::peek) {
    try {
      r = ai::answer(*impl_->store, q, s, recall, impl_->transport, false, [] { return false; });  // a peek keeps nothing
    } catch (const std::exception &x) {
      r = {ai::Code::failed, "", x.what()};
    }
    if (mine) mine->set_value(r);
  } else {
    std::function<ai::Answer()> take;
    if (peek)
      take = [&] {
        ai::Answer x{ai::Code::failed, "", ""};
        try {
          x = peek->get();
        } catch (const std::future_error &) {
        }
        return x.ok() ? x : ai::ask(q, s, recall, impl_->transport);  // the peek's failed or was dropped: asked now
      };
    r = ai::answer(*impl_->store, q, s, recall, impl_->transport, card.prefs.history, wanted, take);
  }
  // What worked is kept for the next requests (InkPeek's remember), in the settings and here.
  if (recall != s.recall) {
    std::lock_guard g(impl_->mu);
    std::lock_guard o(impl_->opt_mu);
    impl_->o.ai.recall = recall;
    update_settings(impl_->o.data, [&](Settings &disk) { disk.ai.recall = recall; });
  }
  return r;
}

bool Core::toggle_saved(const Card &card, const std::string &translation) {
  auto &st = *impl_->store;
  if (card.save_text.empty()) return false;
  if (st.is_saved(card.save_text) || st.is_saved(card.text)) {
    st.unsave(card.save_text);
    impl_->speaker->forget(card.save_text);
    if (card.text != card.save_text) st.unsave(card.text), impl_->speaker->forget(card.text);
    return false;
  }
  auto line = card.save_line.empty() ? translation : card.save_line;
  // Languages you learn: the line is the first one's.
  return st.save(card.save_text, card.save_kind, card.study.empty() ? card.answer : card.study.front().lang, line, card.text).empty();
}

std::vector<Seen> Core::recents(int n) { return impl_->store->recents(n); }

Store &Core::store() { return *impl_->store; }

std::filesystem::path Core::data() const { return impl_->o.data; }

std::string Core::answer() {
  std::lock_guard g(impl_->answer_mu);
  return impl_->notes_answer;
}

LanguageGuess Core::language(const std::string &text, const std::string &answer) {
  std::lock_guard g(impl_->mu);
  auto [lang, other] = impl_->source(text, answer);
  return {lang, other};
}

SectionPage Core::section(const Card &card, int entry, const std::string &key, int page) {
  std::lock_guard g(impl_->mu);
  const int per = 20;  // InkPeek's WordsList.PAGE_SHORT
  SectionPage p;
  if (entry < 0 || entry >= static_cast<int>(card.entries.size())) return p;
  auto &e = card.entries[entry];
  p.key = key, p.word = e.word, p.entry = entry;
  auto &r = e.related;
  if (key == "forms") {
    for (auto &i : r.ipa) p.text += (p.text.empty() ? "" : ", ") + i;
    for (auto &[f, tags] : r.forms) p.items.push_back({f, f, tags, ""});
    p.total = static_cast<int>(p.items.size()), p.pages = 1;
    return p;
  }
  if (key == "ety") return p.text = r.origin, p.pages = 1, p;
  std::vector<std::string> all = key == "rel" ? r.rel : key == "expr" ? r.expr : r.syn;
  if (key == "syn")
    for (auto &a : r.ant) all.push_back("≠ " + a);
  p.total = static_cast<int>(all.size());
  p.pages = std::max(1, (p.total + per - 1) / per);
  p.page = std::clamp(page, 0, p.pages - 1);
  p.first = p.page * per;
  dict::StarDict *d = nullptr;
  for (auto *x : impl_->lib->all())
    if (x->id() == e.id) d = x;
  // The first meaning of each word from the same dictionary (expressions: none).
  for (int i = p.page * per; i < std::min(p.total, (p.page + 1) * per); i++) {
    auto x = all[i];
    auto w = x.starts_with("≠ ") ? x.substr(std::string("≠ ").size()) : x;
    std::string meaning;
    if (d && key != "expr") {
      try {
        auto hs = d->lookup(w);
        auto h = std::find_if(hs.begin(), hs.end(), [&](const dict::Hit &x2) { return x2.word == w; });
        if (h == hs.end()) h = std::find_if(hs.begin(), hs.end(), [&](const dict::Hit &x2) { return text::lower(x2.word) == text::lower(w); });
        if (h != hs.end())
          if (auto l = dict::head_line(h->html)) meaning = dict::Head{h->word, *l, ""}.meaning();
      } catch (const std::exception &) {
      }
    }
    p.items.push_back({x, w, meaning, ""});
  }
  return p;
}

void Core::cancel(int tag) { impl_->tr->cancel(tag); }

void Core::release() {
  impl_->tr->release();
  impl_->speaker->release();
}

Translator::Memory Core::memory() const { return impl_->tr->memory(); }

// One dictionary at a time under the lock: a look-up waits for one index at most, not all of them.
void Core::prepare() {
  impl_->tr->langid("Haus", 1);
  std::size_t gen = 0;
  {
    std::lock_guard g(impl_->mu);
    gen = impl_->gen;
  }
  for (std::size_t i = 0;; i++) {
    std::lock_guard g(impl_->mu);
    if (gen != impl_->gen) return;  // the library was made again: its own prepare follows
    auto all = impl_->lib->all();
    if (i >= all.size()) return;
    try {
      all[i]->prepare();
    } catch (const std::exception &) {
    }
  }
}

void Core::reload() {
  std::lock_guard g(impl_->mu);
  impl_->gen++;
  impl_->lib = std::make_unique<dict::Library>(impl_->o.data / "dicts", impl_->o.data / "index", own(impl_->o.data, impl_->o.dicts));
  impl_->tr->release();
}

void Core::without_files(const std::function<void()> &f) {
  std::lock_guard g(impl_->mu);
  impl_->gen++;
  impl_->lib.reset();
  impl_->tr->release();
  f();
  impl_->lib = std::make_unique<dict::Library>(impl_->o.data / "dicts", impl_->o.data / "index", own(impl_->o.data, impl_->o.dicts));
}

Translator &Core::translator() { return *impl_->tr; }

speech::Speaker &Core::speaker() { return *impl_->speaker; }
anki::Sender &Core::anki() { return *impl_->anki; }

}  // namespace lexipeek
