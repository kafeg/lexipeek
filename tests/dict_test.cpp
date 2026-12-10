// dict and text helpers without packs (the packs: inkpeek_cases_test.cpp).
#include <doctest/doctest.h>
#include "dict/library.hpp"
#include "text/text.hpp"

using namespace lexipeek;

TEST_CASE("lookup key and query cleaning as InkPeek's") {
  CHECK(text::norm_key(" Hau­ser ") == "hauser");
  CHECK(text::norm_key("STRASSE") == "strasse");
  CHECK(text::norm_key("Äpfel") == "äpfel");
  CHECK(text::clean_query("«Haus»,") == "Haus");
  CHECK(text::clean_query("  das   Haus ") == "das Haus");
  CHECK(text::clean_phrase("— Wo ist er?»") == "Wo ist er?");
  CHECK(text::clean_phrase("«¿Dónde está?»") == "¿Dónde está?");
}

TEST_CASE("regex: groups, replace, Unicode letters") {
  text::Regex r("(\\p{L}+)-(\\d)");
  CHECK(r.replace("Haus-1 und Baum-2", "$2:$1") == "1:Haus und 2:Baum");
  CHECK(text::Regex("^\\p{L}+$").matches("Straße"));
  CHECK(!text::Regex("^\\p{L}+$").matches("Haus1"));
  CHECK(text::strip_tags("<b>das</b> Haus &amp; Hof") == "das Haus & Hof");
}

TEST_CASE("head line of a pack article") {
  auto h = dict::head_line("<p class=\"head\"><b>das Haus</b> (Hauses) — дом</p><ol><li>…</li></ol>");
  REQUIRE(h);
  dict::Head head{"Haus", *h, "de"};
  CHECK(head.header() == "das Haus (Hauses)");
  CHECK(head.meaning() == "дом");
  CHECK(!dict::head_line("<p>no head</p>"));
}

TEST_CASE("a card's lines from one dictionary: the first, then a capitalised word's lower-case headword") {
  std::vector<dict::Hit> hits{{"Weg", "a"}, {"wegen", "b"}, {"Wege", "c"}};
  auto r = dict::readings(hits, "Wegen");
  REQUIRE(r.size() == 2);
  CHECK(r[0].word == "Weg");
  CHECK(r[1].word == "wegen");
  CHECK(dict::readings({{"träumen", "a"}, {"Traum", "b"}}, "träume").size() == 1);  // a lower-case word: one line
  CHECK(dict::readings({}, "Wegen").empty());
}

TEST_CASE("a first line's first translation (the line beside the icon)") {
  CHECK(dict::first_translation("das Haus (Hauses, мн. Häuser) — дом, здание, строение") == "дом");
  CHECK(dict::first_translation("das Ungeziefer — вредное насекомое, паразит") == "вредное насекомое");
  CHECK(dict::first_translation("gehen — идти (в разн., знач.), ходить") == "идти (в разн., знач.)");
  CHECK(dict::first_translation("the — чем + comp.; тем + comp.") == "чем + comp.");
  CHECK(dict::first_translation("Kafka — Кафка") == "Кафка");
  CHECK(dict::first_translation("1,5 — полтора") == "полтора");
  CHECK(dict::first_translation("ist").empty());
}

TEST_CASE("separable verbs written apart") {
  auto bases = [](const std::string &f) -> std::vector<std::string> {
    if (f == "mache") return {"machen"};
    if (f == "fängt") return {"fangen"};
    return {};
  };
  auto particle = [](const std::string &v) -> std::string {
    if (v == "zumachen") return "zu";
    if (v == "anfangen") return "an";
    return "";
  };
  auto f = dict::find_separable("Ich mache die Tür zu, und er fängt morgen an.", bases, particle);
  REQUIRE(f.size() == 2);
  CHECK(f[0].verb == "zumachen");
  CHECK(f[0].form == "mache");
  CHECK(f[1].verb == "anfangen");
  CHECK(dict::find_separable("Ich gehe zu Hause.", bases, particle).empty());
  // A long passage: only the clauses within the first words, a clause cut by the limit left out.
  CHECK(dict::find_separable("Ich mache die Tür zu, und er fängt morgen an.", bases, particle, 5).size() == 1);
  CHECK(dict::find_separable("Ich mache die Tür zu, und er fängt morgen an.", bases, particle, 4).empty());
}

TEST_CASE("a pack article's senses and examples") {
  auto s = dict::senses("<p class=\"head\"><b>das Haus</b> — дом</p><ol><li>дом, <i>здание</i><br><small>◆ Ich gehe nach Hause — Я иду "
                        "домой.</small><br><small>◆ Haus &amp; Hof</small></li><li>династия</li>\n<li>спорт. дом<br>(в кёрлинге)</li></ol>");
  REQUIRE(s.size() == 3);
  CHECK(s[0].text == "дом, здание");
  REQUIRE(s[0].examples.size() == 2);
  CHECK(s[0].examples[0] == "◆ Ich gehe nach Hause — Я иду домой.");
  CHECK(s[0].examples[1] == "◆ Haus & Hof");
  CHECK(s[1].examples.empty());
  CHECK(s[2].text == "спорт. дом (в кёрлинге)");
  CHECK(dict::senses("<p>no list</p>").empty());
}
