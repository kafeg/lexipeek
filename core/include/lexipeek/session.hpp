// One card's requests for a shell, once for every OS: CardNav's steps carried out on the core's queues (look-ups and
// sections one at a time, translations one at a time for the process, AI answers at once). Polled on the shell's UI
// thread (Swift takes no callbacks): a newer request turns its older ones into no-ops, and a card's ← or new look-up
// stops only its own translation.
#pragma once
#include <memory>
#include <string>
#include "lexipeek/app.hpp"

namespace lexipeek::app {

class CardSession {
 public:
  static CardSession make(const Engine &e);

  // The AI key for this card's answers ("" none): the shell's credential store, read when the card opens.
  void set_key(const std::string &key);
  void reset();
  void look(const std::string &text, Source source, const std::string &lang = "", const std::string &answer = "");
  void open(const std::string &word);
  void relookup(const std::string &lang, const std::string &answer);
  void back();
  void open_section(int entry, const std::string &key);
  void turn(int by);
  void open_entry(int entry);
  void select(CardTab tab);
  void next_tab(int by);
  void full_entries();
  void use(Method m);  // this card only; Settings → Translation's method is the shell's to save
  void choose_ai();
  void toggle_saved();
  void recheck_saved();  // Notes changed elsewhere: the ☆ again
  void cancel();         // the card closed: its translation stops, what is on its way is dropped (the card stays)
  // Read aloud (M9): the card's ▶ (row -1) or a row's; a press on the one being read stops it. One reading for the app.
  void read(int row = -1);
  // ▶'s menu (CardView::read_menu): the word alone or with the forms in its brackets, read at once. The shell keeps
  // the choice with app::pick_read, as it keeps the method with app::pick_method.
  void choose_read(bool forms);
  void stop_reading();
  // The WAV to play now, once ("" none); played(): it ended. The shell plays while reading() and stops when it is not.
  std::string take_play();
  void played();
  // The system voice (M11): the text for the OS to say now, once (text "": none). The shell says it, calls played()
  // when it ends, and said_failed() when that OS has no voice for its language (the card then says so).
  speech::Read take_say();
  void said_failed();
  bool reading() const;
  // Snapshots only: the card's ▶ drawn in a phase (loading, making, ready) with nothing read.
  void show_reading(speech::Phase p);

  // What arrived since the last poll is applied; true when the card changed (draw it again).
  bool poll();
  // A look-up arrived or ☆ changed since the last call: Notes (history, words) changed.
  bool notes_changed();
  bool busy() const;     // something on its way: keep polling
  bool looking() const;  // a look-up asked, no card yet
  bool has_card() const;
  CardNav nav() const;
  CardView view() const;

 private:
  struct Impl;
  std::shared_ptr<Impl> impl_;
};

// The line beside the icon at the selection (spec M12), drawn by the shell: pending while a translation runs.
struct PeekView {
  std::string line;
  bool pending = false;
  int life = 4;  // seconds the icon stays from this view on: 8 with a line, 0 while pending (until a click elsewhere, a key, a new selection)
};

// Core::peek for the icon at the selection on the card sessions' queues (one look-up, one translation at a time), polled
// on the shell's UI thread like CardSession: a newer ask turns an older one into a no-op.
class Peeker {
 public:
  static Peeker make(const Engine &e);
  void set_key(const std::string &key);  // the AI provider's, as the card's: the line is what the card opens on
  void ask(const std::string &text);
  void cancel();  // the icon went: what is on its way is dropped
  bool poll();    // true when the view changed
  bool busy() const;
  PeekView view() const;

 private:
  struct Impl;
  std::shared_ptr<Impl> impl_;
};

}  // namespace lexipeek::app
