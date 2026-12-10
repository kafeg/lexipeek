// Core tests that need no models.
#include <doctest/doctest.h>
#include "temp.hpp"
#include <atomic>
#include <fstream>
#include <thread>
#include "lexipeek/core.hpp"
#include "text/text.hpp"
#include "lexipeek/mt.hpp"
#include "lexipeek/packs.hpp"
#include "lexipeek/settings.hpp"
#include "lexipeek/views.hpp"
#include "mt/model_host.hpp"
#include "mt/text.hpp"

using namespace lexipeek;
namespace fs = std::filesystem;

TEST_CASE("steps go through English when neither side is English") {
  using V = std::vector<std::pair<std::string, std::string>>;
  CHECK(mt::steps("de", "ru") == V{{"de", "en"}, {"en", "ru"}});
  CHECK(mt::steps("de", "en") == V{{"de", "en"}});
  CHECK(mt::steps("en", "ru") == V{{"en", "ru"}});
  CHECK(mt::steps("de", "de").empty());
}

TEST_CASE("bergamot config picks the files and the gemm precision") {
  auto d = fs::temp_directory_path() / "lexipeek-config-test";
  wipe(d);
  fs::create_directories(d);
  CHECK(mt::bergamot_config(d).empty());
  for (auto n : {"model.deen.intgemm.alphas.bin", "lex.50.50.deen.s2t.bin", "vocab.deen.spm", "set"}) std::ofstream(d / n) << "x";
  auto c = mt::bergamot_config(d);
  CHECK(c.find("gemm-precision: int8shiftAlphaAll") != std::string::npos);
  CHECK(c.find("shortlist: [") != std::string::npos);
  CHECK(c.find("vocab.deen.spm, " + (d / "vocab.deen.spm").string()) != std::string::npos);
  wipe(d);
  fs::create_directories(d);
  for (auto n : {"model.bin", "srcvocab.spm", "trgvocab.spm"}) std::ofstream(d / n) << "x";
  c = mt::bergamot_config(d);
  CHECK(c.find("gemm-precision: int8shiftAll\n") != std::string::npos);
  CHECK(c.find("shortlist") == std::string::npos);
  CHECK(c.find("trgvocab.spm]") != std::string::npos);
  CHECK(c.find("ssplit-mode") == std::string::npos);
  // A multi-target model: Marian keeps each tagged piece one sentence.
  CHECK(mt::bergamot_config(d, true).find("ssplit-mode: sentence\n") != std::string::npos);
  wipe(d);
}

TEST_CASE("a long sentence's pieces for OPUS-MT; its ', ' before a lower-case piece dropped") {
  CHECK(mt::clauses("kurz, und gut") == std::vector<std::string>{"kurz, und gut"});
  auto c = mt::clauses("eins zwei, drei vier; fünf sechs: sieben acht", 22);
  CHECK(c == std::vector<std::string>{"eins zwei, drei vier;", "fünf sechs:", "sieben acht"});
  c = mt::clauses("eins zwei, drei vier; fünf sechs: sieben acht", 18);
  CHECK(c == std::vector<std::string>{"eins zwei,", "drei vier;", "fünf sechs:", "sieben acht"});
  CHECK(mt::clauses(std::string(400, 'x')).size() == 1);  // no place to cut: Marian's own break
  CHECK(mt::unlead("явно должно попадать", ", muss eindeutig") == "muss eindeutig");
  CHECK(mt::unlead("явно", " ; so") == "so");
  CHECK(mt::unlead(", а потом", ", und dann") == ", und dann");
  CHECK(mt::unlead("Das Haus", "Дом") == "Дом");
  CHECK(mt::unlead_lines("Erste Zeile.\n\nEin neuer Absatz.", "Первая строка.\n\n, Новый абзац.") == "Первая строка.\n\nНовый абзац.");
  CHECK(mt::unlead_lines("Eins.\n, und dann", "Один.\n, а потом") == "Один.\n, а потом");
  CHECK(mt::unlead_lines("Eins.\nZwei.", ", Один и два.") == "Один и два.");
}

TEST_CASE("sentences and chunks") {
  auto s = mt::sentences("Er kam spät. Sie wartete!  Warum?");
  REQUIRE(s.size() == 3);
  CHECK(s[0] == "Er kam spät.");
  CHECK(s[2] == "Warum?");
  CHECK(mt::chunks("kurz").size() == 1);
  auto c = mt::chunks("Eins zwei. Drei vier. Fünf sechs.", 22);
  REQUIRE(c.size() == 2);
  CHECK(c[0] == "Eins zwei. Drei vier.");
}

TEST_CASE("utf16 length counts as Kotlin") {
  CHECK(mt::utf16_length("Haus") == 4);
  CHECK(mt::utf16_length("Straße") == 6);
  CHECK(mt::utf16_length("дом") == 3);
  CHECK(mt::utf16_length("😀") == 2);
}

TEST_CASE("prompt template") {
  CHECK(mt::fill("{from}→{to}: {text}", "German", "Russian", "a {to} b") == "German→Russian: a {to} b");
}

TEST_CASE("packs.json") {
  auto m = parse_manifest(R"({"format": 1, "generated": "x", "components": [
    {"id": "opus-a", "kind": "opus", "from": "", "to": "", "covers": ["de-ru", "de-uk"], "tags": {"ru": ">>rus<<"},
     "ram_mb": 3500, "file": {"name": "opus-a.tar.zst", "size": 5, "sha256": "ab"}, "future": [1]},
    {"id": "llm-b", "kind": "llm", "covers": ["de-ru"], "template": "{text}", "names": {"de": "German"}, "cpu": ["asimddp"],
     "file": {"name": "b.gguf", "size": 7, "sha256": "cd"}},
    {"id": "dict-de-ru", "kind": "dict", "from": "de", "to": "ru", "stats": {"coverage": 91.5},
     "file": {"name": "d.zip", "size": 1, "sha256": "ef"}}]})");
  REQUIRE(m.error.empty());
  REQUIRE(m.components.size() == 3);
  CHECK(m.components[0].tags.at("ru") == ">>rus<<");
  CHECK(m.components[0].ram_mb == 3500);
  CHECK(m.components[1].names.at("de") == "German");
  CHECK(m.components[2].coverage == doctest::Approx(91.5));
  CHECK(covering(m, "opus", "de", "uk")->id == "opus-a");
  CHECK(covering(m, "llm", "de", "ru")->id == "llm-b");
  CHECK(!covering(m, "opus", "ru", "de"));
  CHECK(!parse_manifest(R"({"format": 2, "components": []})").error.empty());
  CHECK(!parse_manifest("{").error.empty());
}

TEST_CASE("translator reports a missing model") {
  TranslatorOptions o;
  o.data = fs::temp_directory_path() / "lexipeek-empty";
  Translator tr(o);
  auto r = tr.translate("de", "ru", "Haus", Method::fast);
  CHECK(!r.ok());
  CHECK(r.error.find("model-de-en") != std::string::npos);
  CHECK(tr.translate("de", "de", "Haus", Method::fast).text == "Haus");
  CHECK(!tr.translate("de", "ru", "Haus", Method::direct).ok());
  CHECK(tr.langid("Haus").empty());
}

namespace {
struct Fake : mt::Held {
  int *alive;
  explicit Fake(int *a) : alive(a) { ++*alive; }
  ~Fake() override { --*alive; }
};
}  // namespace

TEST_CASE("model host: one model, idle unload") {
  using namespace std::chrono_literals;
  mt::ModelHost host;
  int alive = 0, loads = 0;
  auto load = [&] { return ++loads, std::make_unique<Fake>(&alive); };
  host.with("a", 200ms, load, [](mt::Held &) {});
  host.with("a", 200ms, load, [](mt::Held &) {});
  CHECK(loads == 1);
  host.with("b", 200ms, load, [](mt::Held &) {});
  CHECK(alive == 1);  // a freed before b
  CHECK(host.held() == "b");
  host.with("b", 50ms, load, [&](mt::Held &) {  // not freed while in use
    std::this_thread::sleep_for(100ms);
    CHECK(host.held() == "b");
  });
  CHECK(until([&] { return host.held().empty(); }));
  CHECK(alive == 0);
  CHECK_THROWS(host.with("c", 50ms, [&]() -> std::unique_ptr<mt::Held> { throw std::runtime_error("x"); }, [](mt::Held &) {}));
  CHECK(host.held().empty());
  host.with("d", 1h, load, [](mt::Held &) {});
  host.release();
  CHECK(alive == 0);
  host.with("e", 0ms, load, [](mt::Held &) {});  // 0: kept until release
  CHECK(host.until() == mt::ModelHost::clock::time_point::max());
  std::this_thread::sleep_for(50ms);
  CHECK(host.held() == "e");
  host.set_idle(30ms);  // the held model too, from its last use
  CHECK(until([&] { return host.held().empty(); }));
  // held() does not wait for a use in progress (the use ends only after it answered).
  std::atomic<bool> in_use{false}, answered{false};
  std::thread t([&] {
    host.with("g", 1h, load, [&](mt::Held &) {
      in_use = true;
      until([&] { return answered.load(); }, 10);
    });
  });
  REQUIRE(until([&] { return in_use.load(); }));
  auto at = mt::ModelHost::clock::now();
  CHECK(host.held() == "g");
  CHECK(mt::ModelHost::clock::now() - at < 5s);
  answered = true;
  t.join();
  host.release();
}

TEST_CASE("core: an empty data dir gives a card without methods") {
  CoreOptions o;
  o.data = fs::temp_directory_path() / "lexipeek-empty";
  Core core(o);
  CHECK(core.lookup(Request{.text = "  "}).kind == Card::Kind::empty);
  auto c = core.lookup(Request{.text = "Das Haus"});
  CHECK(c.kind == Card::Kind::phrase);
  CHECK(c.text == "Das Haus");
  CHECK(core.lookup(Request{.text = "das\u00a0Haus"}).kind == Card::Kind::phrase);  // a web page's &nbsp;
  CHECK(core.lookup(Request{.text = "das\u00a0Haus"}).text == "das Haus");
  CHECK(core.lookup(Request{.text = "Ha\xffus"}).text == "Ha\uFFFDus");  // a lexipeek:// link's %FF
  CHECK(c.answer == "ru");
  CHECK(!c.method);
  CHECK(!core.translate(c).ok());
}

TEST_CASE("settings: defaults, round trip, unknown fields kept") {
  auto d = fs::temp_directory_path() / "lexipeek-settings-test";
  wipe(d);
  auto s = load_settings(d);
  CHECK(s.answer == "ru");
  CHECK(s.lookup.key == "D");
  CHECK(s.input.key == "A");
  fs::create_directories(d);
  std::ofstream(d / "settings.json") << R"({"future": 1, "answer": "en"})";
  s = load_settings(d);
  CHECK(s.answer == "en");
  s.method = Method::direct;
  s.selection_icon = true;
  CHECK(save_settings(d, s).empty());
  auto t = load_settings(d);
  CHECK(t.method == Method::direct);
  CHECK(t.selection_icon);
  CHECK(t.selection_peek.empty());
  CHECK(!t.pin_moved);
  CHECK(!t.selection_peek_grammar);
  s.selection_peek = "words";
  s.selection_peek_grammar = true;
  CHECK(save_settings(d, s).empty());
  CHECK(load_settings(d).selection_peek == "words");
  CHECK(load_settings(d).selection_peek_grammar);
  std::ifstream f(d / "settings.json");
  std::string all((std::istreambuf_iterator<char>(f)), {});
  CHECK(all.find("future") != std::string::npos);
  std::ofstream(d / "settings.json") << "{broken";
  CHECK(load_settings(d).answer == "ru");
  // A field of another type is that field's default only: the sync folder after it stays (a save keeps it).
  std::ofstream(d / "settings.json") << R"({"answer": null, "card": {"font": null}, "sync": "/s", "theme": "dark"})";
  CHECK(load_settings(d).sync == "/s");
  CHECK(load_settings(d).theme == "dark");
  wipe(d);
}

TEST_CASE("core: a card is a look in the history, not the CLI's") {
  auto d = fs::temp_directory_path() / "lexipeek-core-store";
  wipe(d);
  {
    CoreOptions o;
    o.data = d;
    Core core(o);
    core.lookup(Request{.text = "Haus", .source = Source::hotkey});
    core.lookup(Request{.text = "Haus", .source = Source::hotkey});
    core.lookup(Request{.text = "Baum", .source = Source::cli});
    auto r = core.recents(5);
    REQUIRE(r.size() == 1);
    CHECK(r[0].text == "Haus");
    CHECK(r[0].count == 2);
    CHECK(core.lookup(Request{.text = "Haus", .source = Source::cli}).looks == 2);
  }
  wipe(d);
}


TEST_CASE("views: the packs list") {
  auto m = parse_manifest(R"({"format": 1, "components": [
    {"id": "dict-de-ru", "kind": "dict", "from": "de", "to": "ru", "stats": {"coverage": 90}, "file": {"name": "a", "size": 10, "sha256": "d1"}},
    {"id": "dict-it-ru", "kind": "dict", "from": "it", "to": "ru", "stats": {"coverage": 50}, "file": {"name": "b", "size": 10, "sha256": "d2"}},
    {"id": "model-de-en", "kind": "model", "from": "de", "to": "en", "file": {"name": "c", "size": 20, "sha256": "m1"}},
    {"id": "model-en-ru", "kind": "model", "from": "en", "to": "ru", "file": {"name": "d", "size": 30, "sha256": "m2"}},
    {"id": "langid", "kind": "langid", "file": {"name": "e", "size": 1, "sha256": "l"}},
    {"id": "llm-x", "kind": "llm", "name": "Hy-MT2 1.8B", "covers": ["de-ru"], "ram_mb": 5000, "file": {"name": "f", "size": 100, "sha256": "x"}}]})");
  auto rows = pack_rows(m, {{"dict-de-ru", "old"}, {"model-de-en", "m1"}}, Device{4096, {}, "arm64"});
  REQUIRE(rows.size() == 2);
  CHECK(rows[0].title == "German → Russian");
  CHECK(rows[0].level == "full");
  CHECK(!rows[0].installed);
  CHECK(rows[0].missing == 31);  // en-ru and langid
  CHECK(rows[0].base[0].update);
  REQUIRE(rows[0].extras.size() == 1);  // the AI model, no OPUS-MT
  CHECK(rows[0].extras[0].kind == "llm");
  CHECK(rows[0].extras[0].cannot.find("memory") != std::string::npos);
  CHECK(rows[1].level == "experimental");
}

TEST_CASE("packs view: an installed pair's update and menu, an available one's download") {
  auto m = parse_manifest(R"({"format": 1, "components": [
    {"id": "dict-de-ru", "kind": "dict", "from": "de", "to": "ru", "file": {"name": "a", "size": 1, "sha256": "d1"}},
    {"id": "dict-fr-ru", "kind": "dict", "from": "fr", "to": "ru", "file": {"name": "b", "size": 1, "sha256": "d2"}},
    {"id": "model-de-en", "kind": "model", "from": "de", "to": "en", "file": {"name": "c", "size": 10, "sha256": "m1"}},
    {"id": "model-fr-en", "kind": "model", "from": "fr", "to": "en", "file": {"name": "d", "size": 10, "sha256": "m2"}},
    {"id": "model-en-ru", "kind": "model", "from": "en", "to": "ru", "file": {"name": "e", "size": 10, "sha256": "m3"}},
    {"id": "langid", "kind": "langid", "file": {"name": "f", "size": 1, "sha256": "l"}},
    {"id": "opus-a", "kind": "opus", "covers": ["de-ru"], "file": {"name": "g", "size": 100, "sha256": "o2"}},
    {"id": "llm-b", "kind": "llm", "name": "Hy-MT2 1.8B", "covers": ["de-ru"], "ram_mb": 9000, "file": {"name": "h", "size": 1000, "sha256": "x"}}]})");
  std::map<std::string, std::string> have{{"dict-de-ru", "d1"}, {"model-de-en", "m1"}, {"model-en-ru", "m3"}, {"langid", "l"}, {"opus-a", "o1"}};
  auto v = packs_view(m, have, Device{8192, {"asimddp"}, "arm64"});
  CHECK(v.summary == "1 language pair installed");
  REQUIRE(v.installed.size() == 1);
  REQUIRE(v.available.size() == 1);
  auto &de = v.installed[0];
  CHECK(de.button.label == "Update");
  CHECK(de.button.ids == std::vector<std::string>{"opus-a"});  // its file changed
  have["dict-de-ru"] = "old";  // a re-released dictionary is offered too
  CHECK(packs_view(m, have, Device{8192, {"asimddp"}, "arm64"}).installed[0].button.ids == std::vector<std::string>{"dict-de-ru", "opus-a"});
  have["dict-de-ru"] = "d1";
  REQUIRE(de.menu.size() == 3);
  CHECK(de.menu[0].remove);  // OPUS-MT is there
  CHECK(!de.menu[1].enabled);  // the AI model needs more memory
  CHECK(de.menu[1].label.starts_with("Hy-MT2 1.8B: "));
  CHECK(de.menu[2].remove);
  CHECK(de.menu[2].divider);
  CHECK(std::find(de.menu[2].ids.begin(), de.menu[2].ids.end(), "opus-a") != de.menu[2].ids.end());  // removing the pair frees OPUS-MT
  CHECK(v.available[0].button.label == "Download");
  CHECK(v.available[0].button.ids == std::vector<std::string>{"dict-fr-ru", "model-fr-en"});
  CHECK(v.available[0].button.what == "French → Russian");
}

TEST_CASE("text: UTF-8 paths, trim, join, the local day") {
  auto p = text::path_of("/tmp/Wörterbücher/日本");
  CHECK(text::utf8_of(p) == "/tmp/Wörterbücher/日本");
  CHECK(text::utf8_of(p.filename()) == "日本");
  CHECK(text::trim("  a b\t\r\n") == "a b");
  CHECK(text::trim(" ").empty());
  CHECK(text::join({"a", "", "b"}) == "a, , b");
  CHECK(text::join({"x"}, " · ") == "x");
  CHECK(text::local_day(0).size() == 10);
}

TEST_CASE("packs: an AI model's CPU needs per architecture (cpu_by_arch), cpu alone is arm64's") {
  auto m = parse_manifest(R"({"format": 1, "components": [
    {"id": "llm-a", "kind": "llm", "covers": ["de-ru"], "cpu": ["asimddp"],
     "cpu_by_arch": {"arm64": ["asimddp"], "x86_64": ["avx2", "fma"]}, "file": {"name": "a", "size": 1, "sha256": "x"}},
    {"id": "llm-b", "kind": "llm", "covers": ["de-ru"], "cpu": ["asimddp"], "file": {"name": "b", "size": 1, "sha256": "y"}}]})");
  auto &a = m.components[0], &b = m.components[1];
  CHECK(a.cpu_by_arch.at("x86_64") == std::vector<std::string>{"avx2", "fma"});
  CHECK(cannot(a, {8192, {"asimddp"}, "arm64"}).empty());
  CHECK(cannot(a, {8192, {"avx2", "fma"}, "x86_64"}).empty());
  CHECK(cannot(a, {8192, {"avx2"}, "x86_64"}) == "Needs processor features: fma.");
  CHECK(cannot(a, {8192, {}, "riscv64"}) == "Not built for this processor.");
  CHECK(cannot(b, {8192, {"avx2", "fma"}, "x86_64"}) == "Not built for this processor.");  // an older list: arm64 only
  CHECK(cannot(b, {8192, {"asimddp"}, "arm64"}).empty());
}

TEST_CASE("text: a phrase's lines stay lines, blank ones and spaces around them become one break") {
  CHECK(text::clean_phrase("  Own the power\r\n\n  Crypto,   stocks  ") == "Own the power\nCrypto, stocks");
  CHECK(text::clean_phrase("a\tb") == "a b");
}

TEST_CASE("text: a web page's no-break and other Unicode spaces are spaces, its separators line breaks") {
  CHECK(text::plain_spaces("10\u00a0Euro f\u00fcr das\u202fHaus\u3000x") == "10 Euro f\u00fcr das Haus x");
  CHECK(text::plain_spaces("a\u2028b\u2029c") == "a\nb\nc");
  CHECK(text::plain_spaces("Wör\u00adter 👍") == "Wör\u00adter 👍");
}
