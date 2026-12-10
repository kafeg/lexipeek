#include "dict/library.hpp"
#include <algorithm>
#include <map>
#include <set>
#include "text/text.hpp"

namespace lexipeek::dict {

namespace fs = std::filesystem;

std::string Head::header() const {
  auto i = line.find(" — ");
  static const text::Regex edge("^\\s+|\\s+$");
  return edge.replace(i == std::string::npos ? line : line.substr(0, i), "");
}

std::string Head::meaning() const {
  auto i = line.find(" — ");
  static const text::Regex edge("^\\s+|\\s+$");
  return i == std::string::npos ? "" : edge.replace(line.substr(i + std::string(" — ").size()), "");
}

std::vector<Hit> readings(const std::vector<Hit> &hits, const std::string &word) {
  if (hits.empty()) return {};
  std::vector<Hit> out{hits.front()};
  auto lw = text::lower(word);
  if (lw != word)
    for (auto &h : hits)
      if (h.word == lw && std::none_of(out.begin(), out.end(), [&](const Hit &o) { return o.word == h.word && o.html == h.html; })) out.push_back(h);
  return out;
}

std::string first_translation(const std::string &line) {
  auto m = Head{"", line, ""}.meaning();
  int depth = 0;
  for (size_t i = 0; i + 1 < m.size(); i++) {
    char c = m[i];
    if (c == '(' || c == '[') depth++;
    else if ((c == ')' || c == ']') && depth > 0) depth--;
    else if (depth == 0 && (c == ',' || c == ';') && m[i + 1] == ' ') return m.substr(0, i);
  }
  return m;
}

std::optional<std::string> head_line(const std::string &html) {
  static const text::Regex head("<p class=\"head\">(.*?)</p>");
  static const text::Regex edge("^\\s+|\\s+$");
  text::Regex::Match m;
  if (!head.find(html, m)) return std::nullopt;
  return edge.replace(text::strip_tags(m.groups[1]), "");
}

std::vector<Sense> senses(const std::string &html) {
  static const text::Regex li("<li[^>]*>(.*?)</li>", false, true), br("<br\\s*/?>"), small("^\\s*<small>(.*)</small>\\s*$", false, true),
      space("\\s+"), edge("^\\s+|\\s+$");
  auto plain = [&](const std::string &h) { return edge.replace(space.replace(text::strip_tags(h), " "), ""); };
  std::vector<Sense> out;
  for (auto &m : li.all(html)) {
    Sense s;
    // The meaning, then its examples, each after a <br> in <small>.
    auto parts = br.replace(m.groups[1], "\n");
    size_t at = 0;
    while (at <= parts.size()) {
      auto nl = parts.find('\n', at);
      auto part = parts.substr(at, nl == std::string::npos ? std::string::npos : nl - at);
      text::Regex::Match e;
      if (small.find(part, e)) {
        if (auto x = plain(e.groups[1]); !x.empty()) s.examples.push_back(x);
      } else if (auto x = plain(part); !x.empty()) {
        s.text += (s.text.empty() ? "" : " ") + x;
      }
      if (nl == std::string::npos) break;
      at = nl + 1;
    }
    out.push_back(s);
  }
  return out;
}

namespace {

// A word of a text: letters and apostrophes, dashes (Pd) only between letters (InkPeek's Library.WORD).
const text::Regex &word_re() {
  static const text::Regex r("\\p{L}[\\p{L}'’]*(?:\\p{Pd}+\\p{L}[\\p{L}'’]*)*");
  return r;
}

// Runs of dashes and hyphens (Pd) between letters.
const text::Regex &dashes() {
  static const text::Regex r("(?<=\\p{L})\\p{Pd}+(?=\\p{L})");
  return r;
}

// The word with every run of dashes as "-", then "–", then "—" (not the word itself).
std::vector<std::string> dash_variants(const std::string &w) {
  std::vector<std::string> out;
  for (auto d : {"-", "–", "—"})
    if (auto v = dashes().replace(w, d); v != w && std::find(out.begin(), out.end(), v) == out.end()) out.push_back(v);
  return out;
}

}  // namespace

size_t gloss_words(const std::string &txt) {
  auto &word = word_re();
  std::set<std::string> seen;
  for (auto &m : word.all(txt)) seen.insert(text::lower(m.groups[0]));
  return seen.size();
}

std::vector<SeparableFind> find_separable(const std::string &text, const std::function<std::vector<std::string>(const std::string &)> &bases,
                                          const std::function<std::string(const std::string &)> &particle, size_t limit) {
  static const text::Regex token("\\p{L}+|[^\\p{L}\\p{N}\\s]"), letters("^\\p{L}+$");
  static const std::set<std::string> conj{"und", "oder", "aber", "sondern", "denn"};
  std::vector<std::vector<std::string>> clauses(1);
  size_t words = 0;
  for (auto &m : token.all(text)) {
    if (letters.matches(m.groups[0])) {
      // Past the limit: the clause it cuts is left out (its last word read is not its end).
      if (++words > limit) {
        clauses.back().clear();
        break;
      }
      clauses.back().push_back(m.groups[0]);
    } else if (!clauses.back().empty()) {
      clauses.emplace_back();
    }
  }
  std::vector<SeparableFind> out;
  auto add = [&](SeparableFind f) {
    if (std::none_of(out.begin(), out.end(), [&](const SeparableFind &x) { return x.verb == f.verb; })) out.push_back(f);
  };
  for (auto &c : clauses) {
    for (size_t j = 1; j < c.size(); j++) {
      auto &p = c[j];
      if (!text::is_lower(p) || !(j == c.size() - 1 || conj.contains(c[j + 1]))) continue;
      for (size_t i = j; i-- > 0;) {
        if (i > 0 && !text::is_lower(c[i])) continue;
        std::vector<std::string> verbs;
        for (auto &b : bases(text::lower(c[i])))
          if (particle(p + b) == p) verbs.push_back(p + b);
        if (verbs.empty()) continue;
        for (auto &v : verbs) add({c[i], p, v});
        break;
      }
    }
  }
  return out;
}

Library::Library(fs::path packs, fs::path work, Own own) : packs_(std::move(packs)), work_(std::move(work)), own_(std::move(own)) {}

Library::~Library() = default;

void Library::configure(Own own) { own_ = std::move(own); }

std::vector<StarDict *> Library::found() {
  if (held_ > 0 && scanned_) return *scanned_;
  std::vector<std::pair<fs::path, bool>> files;
  std::set<fs::path> seen;
  auto add = [&](const fs::path &root, bool pack) {
    for (auto &f : scan(root)) {
      std::error_code ec;
      auto c = fs::weakly_canonical(f, ec);
      if (!ec && seen.insert(c).second) files.emplace_back(c, pack);
    }
  };
  add(packs_, true);
  for (auto &r : own_.roots) add(r, false);
  std::string stamp;
  for (auto &[f, pack] : files) stamp += (pack ? "p " : "o ") + f.string() + "\n";
  if (stamp != stamp_) {
    std::vector<std::unique_ptr<StarDict>> next;
    for (auto &[f, pack] : files) {
      auto same = std::find_if(dicts_.begin(), dicts_.end(), [&](auto &d) { return d && d->ifo() == f && d->pack() == pack; });
      if (same != dicts_.end()) next.push_back(std::move(*same));
      else {
        // One unreadable .ifo (being rewritten by another app) is skipped, not the whole library.
        try {
          next.push_back(std::make_unique<StarDict>(f, work_, pack));
        } catch (const std::exception &) {
        }
      }
    }
    dicts_ = std::move(next);
    stamp_ = stamp;
  }
  std::vector<StarDict *> out;
  for (auto &d : dicts_) out.push_back(d.get());
  auto rank = [&](StarDict *d) {
    auto i = std::find(own_.order.begin(), own_.order.end(), d->id());
    return i == own_.order.end() ? own_.order.size() : static_cast<size_t>(i - own_.order.begin());
  };
  std::stable_sort(out.begin(), out.end(), [&](StarDict *a, StarDict *b) {
    if (rank(a) != rank(b)) return rank(a) < rank(b);
    if (a->pack() != b->pack()) return a->pack();
    return a->name() < b->name();
  });
  if (held_ > 0) scanned_ = out;
  return out;
}

std::vector<StarDict *> Library::all() {
  auto out = found();
  std::erase_if(out, [&](StarDict *d) { return !d->pack() && std::find(own_.off.begin(), own_.off.end(), d->id()) != own_.off.end(); });
  return out;
}

std::vector<std::pair<StarDict *, std::vector<Hit>>> Library::lookup(const std::string &query, const std::string &answer,
                                                                     const std::string &book) {
  return lookup(query, answer, all(), book);
}

std::vector<std::pair<StarDict *, std::vector<Hit>>> Library::lookup(const std::string &query, const std::string &answer,
                                                                     const std::vector<StarDict *> &among, const std::string &book) {
  auto q = text::clean_query(query);
  auto lq = text::lower(q);
  std::vector<std::pair<StarDict *, std::vector<Hit>>> hits;
  for (auto *d : among) {
    try {
      hits.emplace_back(d, d->lookup(q));
    } catch (const std::exception &) {
      hits.emplace_back(d, std::vector<Hit>{});
    }
  }
  // A dictionary that knows the form (Häuser) names the base form (Haus): looked up in the others too.
  std::vector<std::string> bases;
  for (auto &[d, hs] : hits)
    for (auto &h : hs)
      if (text::lower(h.word) != lq && std::find(bases.begin(), bases.end(), h.word) == bases.end() && bases.size() < 3) bases.push_back(h.word);
  std::vector<std::pair<StarDict *, std::vector<Hit>>> out;
  for (auto &[d, hs] : hits) {
    auto own = hs;
    if (own.empty())
      for (auto &b : bases)
        try {
          for (auto &h : d->lookup(b))
            if (h.word == b) own.push_back(h);
        } catch (const std::exception &) {
        }
    if (!own.empty()) out.emplace_back(d, own);
  }
  // As InkPeek's Library.lookup over the ticked pairs: the packs from the text's language into answer, the own ones too.
  auto pack = [](StarDict *d) { return d->pack(); };
  std::vector<std::pair<StarDict *, std::vector<Hit>>> into, from;
  for (auto &x : out) {
    if (pack(x.first) && x.first->answer() != answer) continue;
    into.push_back(x);
    if (!pack(x.first) || x.first->book() == book) from.push_back(x);
  }
  if (!book.empty() && std::any_of(from.begin(), from.end(), [&](auto &x) { return pack(x.first); })) return from;
  return into.empty() ? out : into;
}

std::vector<std::pair<StarDict *, std::vector<Hit>>> Library::pack_lookup(const std::string &query, const std::string &book,
                                                                          const std::string &answer) {
  auto among = all();
  std::erase_if(among, [&](StarDict *d) { return !d->pack() || d->book() != book || d->answer() != answer; });
  return lookup(query, answer, among, book);
}

std::optional<std::string> Library::dashed(const std::string &word, const std::string &answer, const std::string &book) {
  if (dashes().all(word).empty() || !lookup(word, answer, book).empty()) return std::nullopt;
  auto tries = dash_variants(word);
  tries.push_back(dashes().replace(word, " "));
  for (auto &t : tries)
    if (!lookup(t, answer, book).empty()) return t;
  return "";
}

std::vector<Head> Library::heads(const std::string &query, const std::string &answer, const std::string &book) {
  std::vector<Head> out;
  std::set<std::string> books;
  auto found = lookup(query, answer, book);
  std::stable_partition(found.begin(), found.end(), [&](auto &x) { return x.first->book() == book; });
  for (auto &[d, hs] : found) {
    if (!d->pack() || d->book().empty() || !books.insert(d->book()).second) continue;
    for (auto &h : hs)
      if (auto l = head_line(h.html)) {
        out.push_back({h.word, *l, d->book()});
        break;
      }
  }
  return out;
}

std::vector<GlossLine> Library::gloss(const std::string &txt, const std::string &answer, size_t limit, const std::string &book) {
  auto dicts = all();
  auto matches = word_re().all(txt);
  std::vector<std::string> tokens, words;
  std::set<std::string> seen, starts;
  for (auto &m : matches) {
    if (seen.insert(text::lower(m.groups[0])).second) tokens.push_back(m.groups[0]);
    // A sentence's first word is capitalised by spelling, not by meaning: "Er" is "er". Back over the spaces before it
    // (PCRE2's \s: ASCII), not the whole text before it again for every word.
    auto e = m.begin;
    while (e > 0 && std::string_view(" \t\n\v\f\r").find(txt[e - 1]) != std::string_view::npos) --e;
    auto before = std::string_view(txt).substr(0, e);
    if (before.empty() || std::string_view(".!?:").find(before.back()) != std::string_view::npos || before.ends_with("…")) starts.insert(m.groups[0]);
  }
  using Found = std::vector<std::pair<StarDict *, std::vector<Hit>>>;
  auto look = [&](const std::string &w) {
    Found r;
    auto lw = text::lower(w);
    if (starts.contains(w) && w != lw)
      for (auto &x : lookup(lw, answer, dicts, book))
        if (x.second.front().word == lw) r.push_back(x);
    if (r.empty()) r = lookup(w, answer, dicts, book);
    return r;
  };
  // A dashed word no dictionary knows: its dash variants ("well—known" → well-known), else its parts (half, asleep).
  std::map<std::string, Found> found;
  std::set<std::string> listed;
  auto add = [&](const std::string &w, const std::function<Found()> &r) {
    if (words.size() < limit && listed.insert(text::lower(w)).second) words.push_back(w), found[w] = r();
  };
  for (auto &w : tokens) {
    if (words.size() >= limit) break;
    if (listed.contains(text::lower(w))) continue;
    auto r = look(w);
    for (auto &v : r.empty() ? dash_variants(w) : std::vector<std::string>{})
      if (r.empty()) r = look(v);
    if (!r.empty() || dashes().all(w).empty()) {
      add(w, [&] { return r; });
      continue;
    }
    size_t at = 0;
    for (auto &m : dashes().all(w)) {
      add(w.substr(at, m.begin - at), [&] { return look(w.substr(at, m.begin - at)); });
      at = m.end;
    }
    add(w.substr(at), [&] { return look(w.substr(at)); });
  }
  std::map<std::string, int> known;
  for (auto &w : words)
    for (auto &x : found[w]) known[x.first->id()]++;
  int top = 0;
  for (auto &[id, n] : known) top = std::max(top, n);
  std::vector<GlossLine> out;
  for (auto &w : words) {
    std::vector<std::pair<StarDict *, Head>> cand;
    for (auto &[d, hs] : found[w]) {
      if (known[d->id()] * 2 < top) continue;
      // An own dictionary gives its first meaning.
      if (auto h = head(hs.front())) {
        h->book = d->book();
        if (!h->meaning().empty()) cand.emplace_back(d, *h);
      }
    }
    std::stable_sort(cand.begin(), cand.end(), [&](auto &a, auto &b) {
      bool aa = a.first->answer() != answer, ba = b.first->answer() != answer;
      if (aa != ba) return !aa;
      return known[a.first->id()] > known[b.first->id()];
    });
    out.push_back({w, cand.empty() ? std::nullopt : std::optional<Head>(cand.front().second)});
  }
  return out;
}

std::vector<std::pair<SeparableFind, std::optional<Head>>> Library::separable(const std::string &txt, const std::string &answer) {
  auto dicts = all();
  std::erase_if(dicts, [](StarDict *d) { return !d->pack(); });
  // Each form and verb looked up once: a long passage repeats them in clause after clause.
  std::map<std::string, std::vector<std::string>> bases;
  std::map<std::string, std::string> particles;
  auto finds = find_separable(
      txt,
      [&](const std::string &f) {
        auto [it, fresh] = bases.try_emplace(f);
        if (fresh)
          for (auto *d : dicts)
            for (auto &h : d->lookup(f))
              if (std::find(it->second.begin(), it->second.end(), h.word) == it->second.end()) it->second.push_back(h.word);
        return it->second;
      },
      [&](const std::string &v) {
        auto [it, fresh] = particles.try_emplace(v);
        if (fresh)
          for (auto *d : dicts)
            if (auto r = d->related(v); r && !r->sep.empty()) {
              it->second = r->sep;
              break;
            }
        return it->second;
      });
  std::vector<std::pair<SeparableFind, std::optional<Head>>> out;
  for (auto &f : finds) {
    auto hs = heads(f.verb, answer);
    out.emplace_back(f, hs.empty() ? std::nullopt : std::optional<Head>(hs.front()));
  }
  return out;
}

int Library::rank(const std::string &word, const std::string &book) {
  for (auto *d : all())
    if (d->book() == book)
      if (auto r = d->related(word); r && r->rank > 0) return r->rank;
  return 0;
}

bool Library::knows(const std::string &book, const std::string &answer, const std::string &word) {
  for (auto *d : all())
    if (d->book() == book && (answer.empty() || d->answer() == answer)) {
      try {
        return !d->lookup(word).empty();
      } catch (const std::exception &) {
        return false;
      }
    }
  return false;
}

}  // namespace lexipeek::dict
