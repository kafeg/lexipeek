#define PCRE2_CODE_UNIT_WIDTH 8
#include "text/text.hpp"
#include <algorithm>
#include <fstream>
#include <iterator>
#include <vector>
#include <pcre2.h>
#include <ctime>
#include <stdexcept>
#include <utf8proc.h>

namespace lexipeek::text {

struct Regex::Impl {
  pcre2_code *code = nullptr;
};

Regex::Regex(std::string_view pattern, bool ignore_case, bool dotall) : impl_(std::make_unique<Impl>()) {
  int err = 0;
  PCRE2_SIZE at = 0;
  uint32_t flags = PCRE2_UTF | (ignore_case ? PCRE2_CASELESS : 0) | (dotall ? PCRE2_DOTALL : 0);
  impl_->code = pcre2_compile(reinterpret_cast<PCRE2_SPTR>(pattern.data()), pattern.size(), flags, &err, &at, nullptr);
  if (!impl_->code) throw std::runtime_error("Bad regex: " + std::string(pattern));
  pcre2_jit_compile(impl_->code, PCRE2_JIT_COMPLETE);
}

Regex::~Regex() { pcre2_code_free(impl_->code); }

namespace {
bool match(pcre2_code *code, std::string_view s, Regex::Match &m, size_t from, uint32_t options) {
  auto *md = pcre2_match_data_create_from_pattern(code, nullptr);
  int n = pcre2_match(code, reinterpret_cast<PCRE2_SPTR>(s.data()), s.size(), from, options, md, nullptr);
  bool ok = n > 0;
  if (ok) {
    auto *ov = pcre2_get_ovector_pointer(md);
    m.begin = ov[0];
    m.end = ov[1];
    m.groups.clear();
    for (int i = 0; i < n; i++)
      m.groups.emplace_back(ov[2 * i] == PCRE2_UNSET ? std::string() : std::string(s.substr(ov[2 * i], ov[2 * i + 1] - ov[2 * i])));
  }
  pcre2_match_data_free(md);
  return ok;
}
}  // namespace

bool Regex::find(std::string_view s, Match &m, size_t from) const { return match(impl_->code, s, m, from, 0); }

std::vector<Regex::Match> Regex::all(std::string_view s) const {
  std::vector<Match> out;
  Match m;
  // The text's UTF-8 checked by the first match only: checked again at every match, a long text took quadratic time.
  for (size_t from = 0; from <= s.size() && match(impl_->code, s, m, from, out.empty() ? 0 : PCRE2_NO_UTF_CHECK);) {
    out.push_back(m);
    if (m.end == m.begin) {
      // An empty match: step over one UTF-8 character.
      from = m.end + 1;
      while (from < s.size() && (static_cast<unsigned char>(s[from]) & 0xC0) == 0x80) from++;
    } else {
      from = m.end;
    }
  }
  return out;
}

bool Regex::matches(std::string_view s) const {
  Match m;
  return find(s, m) && m.begin == 0 && m.end == s.size();
}

std::string Regex::replace(std::string_view s, const std::function<std::string(const Match &)> &with) const {
  std::string out;
  size_t last = 0;
  for (auto &m : all(s)) {
    out.append(s.substr(last, m.begin - last));
    out += with(m);
    last = m.end;
  }
  out.append(s.substr(last));
  return out;
}

std::string Regex::replace(std::string_view s, std::string_view with) const {
  return replace(s, [&](const Match &m) {
    std::string r;
    for (size_t i = 0; i < with.size(); i++) {
      if (with[i] == '$' && i + 1 < with.size() && with[i + 1] >= '0' && with[i + 1] <= '9') {
        auto g = static_cast<size_t>(with[++i] - '0');
        if (g < m.groups.size()) r += m.groups[g];
      } else {
        r += with[i];
      }
    }
    return r;
  });
}

namespace {

template <class F>
void each(std::string_view s, F f) {
  auto p = reinterpret_cast<const utf8proc_uint8_t *>(s.data());
  auto left = static_cast<utf8proc_ssize_t>(s.size());
  while (left > 0) {
    utf8proc_int32_t cp;
    auto k = utf8proc_iterate(p, left, &cp);
    if (k <= 0) { k = 1; cp = 0xFFFD; }
    f(cp);
    p += k;
    left -= k;
  }
}

void put(std::string &out, utf8proc_int32_t cp) {
  utf8proc_uint8_t buf[4];
  auto n = utf8proc_encode_char(cp, buf);
  out.append(reinterpret_cast<char *>(buf), static_cast<size_t>(n));
}

const Regex &spaces() {
  static const Regex r("\\s+");
  return r;
}

std::string no_soft_hyphens(std::string_view s) {
  std::string out;
  each(s, [&](utf8proc_int32_t c) {
    if (c != 0xAD) put(out, c);
  });
  return out;
}

}  // namespace

// Java's toLowerCase(Locale.ROOT), as InkPeek: per character, and the full mapping's İ → i̇ and a word's final Σ → ς.
std::string lower(std::string_view s) {
  std::vector<utf8proc_int32_t> cs;
  each(s, [&](utf8proc_int32_t c) { cs.push_back(c); });
  auto mark = [](utf8proc_int32_t c) {
    auto k = utf8proc_category(c);
    return k == UTF8PROC_CATEGORY_MN || k == UTF8PROC_CATEGORY_ME || k == UTF8PROC_CATEGORY_CF;
  };
  auto cased = [](utf8proc_int32_t c) { return utf8proc_tolower(c) != c || utf8proc_toupper(c) != c || utf8proc_category(c) == UTF8PROC_CATEGORY_LT; };
  auto near = [&](size_t i, int step) {
    for (auto j = static_cast<std::ptrdiff_t>(i) + step; j >= 0 && j < static_cast<std::ptrdiff_t>(cs.size()); j += step)
      if (!mark(cs[static_cast<size_t>(j)])) return cased(cs[static_cast<size_t>(j)]);
    return false;
  };
  std::string out;
  for (size_t i = 0; i < cs.size(); i++) {
    if (cs[i] == 0x130) put(out, 'i'), put(out, 0x307);
    else if (cs[i] == 0x3A3 && near(i, -1) && !near(i, 1)) put(out, 0x3C2);
    else put(out, utf8proc_tolower(cs[i]));
  }
  return out;
}

bool is_lower(std::string_view s) { return lower(s) == s; }

std::int32_t java_hash(std::string_view s) {
  std::uint32_t h = 0;
  each(s, [&](utf8proc_int32_t c) {
    auto cp = static_cast<std::uint32_t>(c);
    if (cp < 0x10000) {
      h = h * 31 + cp;
    } else {
      cp -= 0x10000;
      h = h * 31 + (0xD800 + (cp >> 10));
      h = h * 31 + (0xDC00 + (cp & 0x3FF));
    }
  });
  return static_cast<std::int32_t>(h);
}

std::string valid_utf8(std::string_view s) {
  std::string out;
  out.reserve(s.size());
  each(s, [&](utf8proc_int32_t cp) { put(out, cp); });
  return out;
}

std::string nfc(std::string_view s) {
  utf8proc_uint8_t *r = nullptr;
  auto n = utf8proc_map(reinterpret_cast<const utf8proc_uint8_t *>(s.data()), static_cast<utf8proc_ssize_t>(s.size()), &r,
                        static_cast<utf8proc_option_t>(UTF8PROC_STABLE | UTF8PROC_COMPOSE));
  if (n < 0) return std::string(s);
  std::string out(reinterpret_cast<char *>(r), static_cast<size_t>(n));
  free(r);
  return out;
}

std::string norm_key(std::string_view s) { return lower(trim_space(no_soft_hyphens(nfc(s)))); }

std::string turkish_key(std::string_view raw) {
  auto s = nfc(raw);
  if (s.find("\xC4\xB0") == std::string::npos && s.find('I') == std::string::npos) return "";
  std::string t;
  for (size_t i = 0; i < s.size(); i++)
    if (s.compare(i, 2, "\xC4\xB0") == 0) t += 'i', i++;
    else if (s[i] == 'I') t += "\xC4\xB1";
    else t += s[i];
  return norm_key(t);
}

bool is_space(std::int32_t c) {
  auto cat = utf8proc_category(c);
  return cat == UTF8PROC_CATEGORY_ZS || cat == UTF8PROC_CATEGORY_ZL || cat == UTF8PROC_CATEGORY_ZP || (c >= 9 && c <= 13) ||
         (c >= 0x1c && c <= 0x1f);
}

std::string trim_space(std::string_view s) {
  size_t from = s.size(), to = 0;
  for (size_t at = 0; at < s.size();) {
    utf8proc_int32_t c;
    auto n = utf8proc_iterate(reinterpret_cast<const utf8proc_uint8_t *>(s.data() + at), static_cast<utf8proc_ssize_t>(s.size() - at), &c);
    if (n <= 0) n = 1, c = 0xFFFD;
    if (!is_space(c)) from = std::min(from, at), to = at + static_cast<size_t>(n);
    at += static_cast<size_t>(n);
  }
  return from < to ? std::string(s.substr(from, to - from)) : std::string();
}

bool blank(std::string_view s) { return trim_space(s).empty(); }

std::string plain_spaces(std::string_view s) {
  std::string out;
  each(s, [&](utf8proc_int32_t c) {
    auto cat = utf8proc_category(c);
    if (cat == UTF8PROC_CATEGORY_ZS) out += ' ';
    else if (cat == UTF8PROC_CATEGORY_ZL || cat == UTF8PROC_CATEGORY_ZP) out += '\n';
    else put(out, c);
  });
  return out;
}

namespace {

// Opening quotes and brackets → the closing ones that pair with them (InkPeek's PAIRS).
std::u32string_view closers(utf8proc_int32_t c) {
  static const std::vector<std::pair<char32_t, std::u32string_view>> pairs = {
      {U'(', U")"}, {U'[', U"]"}, {U'{', U"}"}, {U'（', U"）"}, {U'［', U"］"}, {U'«', U"»"}, {U'»', U"«"}, {U'‹', U"›"}, {U'›', U"‹"},
      {U'“', U"”"}, {U'„', U"“”"}, {U'‚', U"‘’"}, {U'‘', U"’"}, {U'"', U"\""}, {U'\'', U"'"}, {U'「', U"」"}, {U'『', U"』"}, {U'《', U"》"},
      {U'〈', U"〉"}};
  for (auto &[o, cl] : pairs)
    if (static_cast<utf8proc_int32_t>(o) == c) return cl;
  return {};
}

bool closes(utf8proc_int32_t o, utf8proc_int32_t c) { return closers(o).find(static_cast<char32_t>(c)) != std::u32string_view::npos; }

bool edge(utf8proc_int32_t c) {
  auto k = utf8proc_category(c);
  return c == ' ' || (c >= 9 && c <= 13) || (k >= UTF8PROC_CATEGORY_PC && k <= UTF8PROC_CATEGORY_SO);
}

}  // namespace

std::string clean_query(std::string_view s) {
  auto t = spaces().replace(no_soft_hyphens(nfc(s)), " ");
  std::vector<utf8proc_int32_t> c;
  std::vector<size_t> at;  // each code point's byte offset, then the end
  size_t pos = 0;
  each(t, [&](utf8proc_int32_t x) {
    at.push_back(pos);
    utf8proc_uint8_t buf[4];
    pos += static_cast<size_t>(utf8proc_encode_char(x, buf));
    c.push_back(x);
  });
  at.push_back(t.size());
  auto any = [&](size_t from, size_t to, auto f) { return std::any_of(c.begin() + static_cast<long>(from), c.begin() + static_cast<long>(to), f); };
  // A pair around the word goes together; a quote or bracket paired inside stays ("(s)he").
  size_t a = 0, b = c.size();
  while (a < b) {
    auto f = c[a], l = c[b - 1];
    if (b - a >= 2 && closes(f, l)) a++, b--;
    else if (edge(f) && !any(a + 1, b, [&](auto x) { return closes(f, x); })) a++;
    else if (edge(l) && !any(a, b - 1, [&](auto x) { return closes(x, l); })) b--;
    else break;
  }
  return a < b ? t.substr(at[a], at[b] - at[a]) : std::string();
}

std::string spaced(std::string_view s) {
  static const Regex breaks("[^\\S\\n]*\\n\\s*"), blanks("[^\\S\\n]+"), ends("^\\s+|\\s+$");
  return ends.replace(blanks.replace(breaks.replace(no_soft_hyphens(nfc(s)), "\n"), " "), "");
}

std::string clean_phrase(std::string_view s) {
  static const Regex start("^(?:(?![¿¡])[\\p{P}\\p{S}\\s])+");
  static const Regex end("(?:(?![.!?…。！？])[\\p{P}\\p{S}\\s])+$");
  // Lines stay lines (a selection of paragraphs, a list): blank lines and spaces around them become one line break.
  static const Regex breaks("[^\\S\\n]*\\n\\s*");
  static const Regex blanks("[^\\S\\n]+");
  auto t = blanks.replace(breaks.replace(no_soft_hyphens(nfc(s)), "\n"), " ");
  return end.replace(start.replace(t, ""), "");
}

std::string unescape(std::string_view s) {
  static const Regex e("&(lt|gt|quot|#x27|#39|amp|nbsp);");
  return e.replace(s, [](const Regex::Match &m) -> std::string {
    auto &n = m.groups[1];
    if (n == "lt") return "<";
    if (n == "gt") return ">";
    if (n == "quot") return "\"";
    if (n == "amp") return "&";
    if (n == "nbsp") return " ";
    return "'";
  });
}

std::string strip_tags(std::string_view html) {
  static const Regex tags("<[^>]+>");
  return unescape(tags.replace(html, ""));
}

std::string escape(std::string_view s) {
  std::string out;
  for (char c : s) {
    if (c == '&') out += "&amp;";
    else if (c == '<') out += "&lt;";
    else if (c == '>') out += "&gt;";
    else out += c;
  }
  return out;
}

std::filesystem::path path_of(std::string_view utf8) {
  return std::filesystem::path(std::u8string(reinterpret_cast<const char8_t *>(utf8.data()), utf8.size()));
}

std::string utf8_of(const std::filesystem::path &p) {
  auto u = p.u8string();
  return std::string(reinterpret_cast<const char *>(u.data()), u.size());
}

std::FILE *open_file(const std::filesystem::path &p, const char *mode) {
#ifdef _WIN32
  std::wstring m(mode, mode + std::char_traits<char>::length(mode));
  return _wfopen(p.c_str(), m.c_str());
#else
  return std::fopen(p.c_str(), mode);
#endif
}

std::string read_file(const std::filesystem::path &p) {
  std::ifstream f(p, std::ios::binary);
  return {std::istreambuf_iterator<char>(f), {}};
}

std::string trim(std::string_view s) {
  auto space = [](char c) { return c == ' ' || c == '\t' || c == '\n' || c == '\r'; };
  while (!s.empty() && space(s.front())) s.remove_prefix(1);
  while (!s.empty() && space(s.back())) s.remove_suffix(1);
  return std::string(s);
}

std::string join(const std::vector<std::string> &items, std::string_view sep) {
  std::string out;
  for (size_t i = 0; i < items.size(); i++) out += (i ? std::string(sep) : "") + items[i];
  return out;
}

namespace {
std::string local(std::int64_t ms, const char *format) {
  auto t = static_cast<std::time_t>(ms / 1000);
  std::tm tm{};
#ifdef _WIN32
  localtime_s(&tm, &t);
#else
  localtime_r(&t, &tm);
#endif
  char b[32];
  std::strftime(b, sizeof b, format, &tm);
  return b;
}
}  // namespace

std::string local_day(std::int64_t ms) { return local(ms, "%Y-%m-%d"); }
std::string local_time(std::int64_t ms) { return local(ms, "%Y-%m-%d %H:%M"); }

}  // namespace lexipeek::text
