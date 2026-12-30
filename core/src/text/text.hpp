// Text helpers shared by the modules: PCRE2 regex, InkPeek's lookup key, lower case, HTML of the packs' articles.
#pragma once
#include <cstdint>
#include <cstdio>
#include <filesystem>
#include <functional>
#include <memory>
#include <string>
#include <string_view>
#include <vector>

namespace lexipeek::text {

// A compiled PCRE2 pattern in UTF mode (\p{L} Unicode, \s ASCII as in Java's regex).
class Regex {
 public:
  explicit Regex(std::string_view pattern, bool ignore_case = false, bool dotall = false);
  ~Regex();
  Regex(const Regex &) = delete;
  Regex &operator=(const Regex &) = delete;

  struct Match {
    size_t begin = 0, end = 0;          // bytes
    std::vector<std::string> groups;    // 0: the whole match
  };
  bool find(std::string_view s, Match &m, size_t from = 0) const;
  std::vector<Match> all(std::string_view s) const;
  bool matches(std::string_view s) const;  // the whole string
  std::string replace(std::string_view s, std::string_view with) const;  // every match; "$1" = group 1
  std::string replace(std::string_view s, const std::function<std::string(const Match &)> &with) const;

 private:
  struct Impl;
  std::unique_ptr<Impl> impl_;
};

// Kotlin's lowercase() (Locale.ROOT), code point by code point.
std::string lower(std::string_view s);
std::string nfc(std::string_view s);
// Each byte that is not valid UTF-8 as U+FFFD (a lexipeek:// link's %FF): JSON and PCRE2 take only valid UTF-8.
std::string valid_utf8(std::string_view s);
// InkPeek's normKey: NFC, soft hyphens out, trimmed, lower case.
std::string norm_key(std::string_view s);
// The key with Turkish capitals, tried when norm_key's finds nothing (InkPeek's turkishKey): "İyi" → iyi, "Işık" → ışık; "" without İ or I.
std::string turkish_key(std::string_view s);
// Whitespace as InkPeek's (Kotlin's isWhitespace): space separators (no-break ones too), line and paragraph separators,
// TAB LF VT FF CR, U+001C–U+001F; [s] without it at its edges; [s] empty or only that.
bool is_space(std::int32_t c);
std::string trim_space(std::string_view s);
bool blank(std::string_view s);
// Unicode spaces (no-break, thin, ideographic…) as plain spaces, line and paragraph separators as line breaks: web
// pages' &nbsp; would join words.
std::string plain_spaces(std::string_view s);
// InkPeek's cleanQuery: soft hyphens out, spaces collapsed, punctuation, symbols and spaces at the edges out (a pair of
// quotes or brackets around it together, one paired inside kept).
std::string clean_query(std::string_view s);
// InkPeek's spaced: a phrase as the card shows it and translation gets it — NFC, no soft hyphen, spaces collapsed (lines
// kept, as clean_phrase), trimmed.
std::string spaced(std::string_view s);
// InkPeek's cleanPhrase: like clean_query, but ¿¡ at the start and .!?… at the end stay.
std::string clean_phrase(std::string_view s);
// Tags out, the five entities back.
std::string strip_tags(std::string_view html);
std::string unescape(std::string_view s);
std::string escape(std::string_view s);
bool is_lower(std::string_view s);  // equal to its lower case
// Java's String.hashCode over UTF-16 units (InkPeek's versions of kept answers).
std::int32_t java_hash(std::string_view s);

// Paths and UTF-8 strings (settings, the facade, the shells): never the system's code page (Windows).
std::filesystem::path path_of(std::string_view utf8);
std::string utf8_of(const std::filesystem::path &p);
std::FILE *open_file(const std::filesystem::path &p, const char *mode);
std::string read_file(const std::filesystem::path &p);  // whole, as bytes; "" when it cannot be read

// Text bits used all over: edges' spaces out, items joined, a byte count as "84 MB", a local day as "2026-10-27".
std::string trim(std::string_view s);
std::string join(const std::vector<std::string> &items, std::string_view sep = ", ");
std::string local_day(std::int64_t ms);
std::string local_time(std::int64_t ms);  // "2026-10-28 14:02"

}  // namespace lexipeek::text
