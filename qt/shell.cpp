#include "shell.hpp"
#include "fluent.hpp"
#include "ui.hpp"
#include <QApplication>
#include <QGuiApplication>
#include <QLocale>
#include <QtConcurrent>
#include <QPainter>
#include <QScreen>
#include <QStyleHints>
#include <algorithm>

namespace lexipeek::qt {

namespace {
constexpr int translate_key = 1, input_key = 2;

// In the middle of the screen with the cursor (where it already is when it is open).
void present(QWidget *w) {
  if (!w->isVisible()) {
    auto *s = QGuiApplication::screenAt(QCursor::pos());
    auto g = (s ? s : QGuiApplication::primaryScreen())->availableGeometry();
    // A window with its own size keeps it (the LexiPeek window, Settings); the others fit their content.
    if (w->sizeHint().isValid() && w->size().width() < w->sizeHint().width()) w->adjustSize();
    w->move(g.center() - QPoint(w->width() / 2, w->height() / 2));
  }
  w->show();
  w->raise();
  w->activateWindow();
}
// The menu bar's glyph in the taskbar's colour; ⚠ when warn.
QIcon tray_icon(bool warn) {
#ifdef __linux__
  // Panels are light or dark whatever the apps are: the app's own icon, as Linux apps show (⚠ in its corner).
  QIcon i;
  for (int px : {16, 32, 64}) {
    QPixmap pm(QString(":/icons/icon_%1.png").arg(px));
    if (warn) {
      QPainter p(&pm);
      fluent::icon(fluent::Glyph::warning, QColor("#e8a400")).paint(&p, QRect(px / 2, px / 2, px / 2, px / 2));
    }
    i.addPixmap(pm);
  }
  return i;
#else
  bool light = platform::taskbar_light();
  if (warn) return fluent::icon(fluent::Glyph::warning, light ? Qt::black : Qt::white);
  QIcon i;
  for (int px : {16, 20, 24, 32}) i.addFile(QString(":/icons/tray_%1_%2.png").arg(light ? "black" : "white").arg(px));
  return i;
#endif
}
}  // namespace

Shell::Shell(CoreClient &client) : c_(client), popup_(client), icon_(client) {
  QApplication::setQuitOnLastWindowClosed(false);
  QApplication::setWindowIcon(QIcon(":/icons/icon_256.png"));
  update_tray();
  // Light or dark mode switches the taskbar too (a custom mode sets it alone: seen at the next switch or launch).
  connect(QGuiApplication::styleHints(), &QStyleHints::colorSchemeChanged, this, &Shell::update_tray);
  // A pack installed or removed anywhere (Settings, the first run, the CLI): the icon follows.
  connect(&health_, &QTimer::timeout, this, [this] {
    if (app::has_pair(c_.data()) != pair_) update_tray();
    // As the Mac's memory pressure: once when memory gets low, off the window's thread.
    bool low = platform::memory_low();
    if (low && !low_) c_.worker.start([e = c_.engine] { e.release(); });
    low_ = low;
  });
  health_.start(2000);
  connect(&reading_, &QFutureWatcher<std::optional<platform::Selected>>::finished, this, &Shell::selection_read);
  tray_.setContextMenu(&menu_);
  connect(&menu_, &QMenu::aboutToShow, this, &Shell::fill_menu);
  connect(&tray_, &QSystemTrayIcon::activated, this, [this](QSystemTrayIcon::ActivationReason r) {
    if (r == QSystemTrayIcon::Trigger || r == QSystemTrayIcon::DoubleClick) open_main();
  });
  // The AI key per request, from the OS's store (never kept by the core).
  auto key = [this] { return platform::secret(app::ai_provider(c_.data())); };
  popup_.model.key = key;
  icon_.key = key;
  connect(popup_.card, &CardWidget::openPane, this, &Shell::open_settings);
  connect(&icon_, &SelectionIcon::open, this, [this](const platform::Selected &s) { popup_.show_card(s.text, Source::hotkey, s.bounds, false); });
  tray_.show();
  apply();
}

void Shell::apply() {
  // The app's language (Settings → General) at once, as on the Mac.
  auto ui = QLocale::system().uiLanguages();
  app::set_language(c_.data(), (ui.isEmpty() ? QLocale::system().name() : ui.first()).left(2).toStdString());
  s_ = app::settings(c_.data());
  popup_.pin_moved = s_.pin_moved;
  icon_.set_enabled(s_.selection_icon, s_.ignore_apps);
  QGuiApplication::styleHints()->setColorScheme(s_.theme == "light"  ? Qt::ColorScheme::Light
                                                : s_.theme == "dark" ? Qt::ColorScheme::Dark
                                                                     : Qt::ColorScheme::Unknown);
  fluent::apply();
  register_hotkeys();
  c_.configure();
  update_tray();
}

void Shell::register_hotkeys() {
  bool a = platform::register_hotkey(translate_key, s_.lookup, [this] { translate_selection(); });
  bool b = platform::register_hotkey(input_key, s_.input, [this] { type_text(); });
  keys_ = a && b;
  lookup_error_ = a ? "" : t("hk_taken").toStdString(), input_error_ = b ? "" : t("hk_taken").toStdString();
  // No global hotkeys for apps here (Wayland without the portal): the desktop's shortcuts run the program instead.
  if (auto program = os::desktop_shortcuts(); !program.empty()) {
    keys_ = true;
    lookup_error_ = lexipeek::tr("hk_desktop", {program + " --lookup-selection"}), input_error_ = lexipeek::tr("hk_desktop", {program + " --input"});
  }
  if (settings_) settings_->hotkey_errors(lookup_error_, input_error_);
  if (main_) main_->lookup_key = app::hotkey_label(s_.lookup), main_->input_key = app::hotkey_label(s_.input);
}

// With a card open: another selection opens its card at once; the same one or none closes it.
void Shell::translate_selection() {
  auto app = platform::front_app();
  bool off = std::find(s_.ignore_apps.begin(), s_.ignore_apps.end(), app) != s_.ignore_apps.end();
  if (off) return popup_.close_card();
  if (reading_.isRunning()) return;
  reading_open_ = popup_.open(), reading_app_ = app;
  reading_.setFuture(QtConcurrent::run(platform::selection));
}

void Shell::selection_read() {
  auto s = reading_.result();
  if (s) s->bounds = platform::logical(s->bounds);
  auto step = app::hotkey_step(reading_open_, s.has_value(), s ? s->text : "", popup_.shown);
  if (step == app::HotkeyStep::close) return popup_.close_card();
  if (step == app::HotkeyStep::show) return popup_.show_card(s->text, Source::hotkey, s->bounds, false);
  // Nothing read: say which app, type meanwhile.
  popup_.show_card(std::nullopt, Source::input, {}, true);
  if (!reading_app_.empty()) {
    popup_.model.unread = reading_app_;
    popup_.card->rebuild();
  }
}

void Shell::update_tray() {
  pair_ = app::has_pair(c_.data());
  tray_.setIcon(tray_icon(!pair_ || !keys_));
  tray_.setToolTip(!pair_ ? "LexiPeek — " + t("nopack_t") : !keys_ ? "LexiPeek — " + t("hk_taken_t") : QString("LexiPeek"));
  if (main_) main_->refresh();
}

void Shell::type_text() {
  if (popup_.open() && popup_.model.input) return popup_.close_card();
  popup_.show_card(std::nullopt, Source::input, {}, true);
}

void Shell::open_main(int page) {
  if (!main_) {
    main_ = new MainWindow(c_);
    main_->card.key = popup_.model.key;
    main_->lookup_key = app::hotkey_label(s_.lookup), main_->input_key = app::hotkey_label(s_.input);
    connect(main_, &MainWindow::openSettings, this, &Shell::open_settings);
    connect(main_, &MainWindow::openAbout, this, &Shell::open_about);
    connect(main_, &MainWindow::openFirstRun, this, &Shell::open_first_run);
  }
  if (page >= 0) main_->show_page(page);
  main_->refresh();
  present(main_);
}

void Shell::open_settings(int section, int tab) {
  if (!settings_) {
    settings_ = new SettingsWindow(c_);
    connect(settings_, &SettingsWindow::changed, this, &Shell::apply);
    connect(settings_, &SettingsWindow::openFirstRun, this, &Shell::open_first_run);
    settings_->hotkey_errors(lookup_error_, input_error_);
  }
  if (section >= 0) settings_->select(static_cast<SettingsSection>(section), tab);
  settings_->refresh();
  present(settings_);
}

// The first pair and its download, the hotkey; closed, it opens at launch only while no pair is installed.
void Shell::open_first_run() {
  if (!first_) {
    first_ = new FirstRunWindow(c_);
    connect(first_, &FirstRunWindow::finished, this, &Shell::apply);
  }
  first_->state.hotkey = app::hotkey_label(s_.lookup);
  first_->state.input = app::hotkey_label(s_.input);
  first_->refresh();
  present(first_);
  first_->start();
}

void Shell::open_about() {
  if (!about_) about_ = new AboutWindow(c_);
  about_->refresh();
  present(about_);
}

// lexipeek://lookup?text=… (the card with it), lexipeek://input (the card to type in), --lookup-selection / --input (as
// the hotkeys); a launch without one opens the window.
void Shell::handle(const QStringList &args) {
  for (auto &a : args) {
    // A desktop's own shortcut instead of a hotkey (Wayland, spec M10).
    if (a == "--lookup-selection") return translate_selection();
    if (a == "--input") return type_text();
    if (!a.startsWith("lexipeek:", Qt::CaseInsensitive)) continue;
    auto l = app::link(a.toStdString());
    if (l.input) return popup_.show_card(std::nullopt, Source::input, {}, true);
    if (l.lookup) return popup_.show_card(l.text, Source::url, {}, false);
    return;
  }
  open_main();
}

// Built on every open: Recents and the memory line stay current.
void Shell::fill_menu() {
  menu_.clear();
  if (!pair_) {
    menu_.addAction(fluent::icon(fluent::Glyph::warning), t("menu_setup"), this, &Shell::open_first_run);
    menu_.addAction(t("nopack_t"))->setEnabled(false);
    menu_.addSeparator();
  }
  if (!keys_) {
    menu_.addAction(fluent::icon(fluent::Glyph::warning), t("menu_hotkeys"), this, [this] { open_settings(static_cast<int>(SettingsSection::general), 1); });
    menu_.addAction(t("hk_taken_t"))->setEnabled(false);
    menu_.addSeparator();
  }
  menu_.addAction(t("menu_open"), this, [this] { open_main(); });
  // One submenu kept (menu_.clear() would leave a new one behind on every open).
  auto *recents = &recents_;
  recents->clear();
  recents->setTitle(t("recents"));
  menu_.addMenu(recents);
  for (auto &r : c_.engine.recents(app::recents_shown())) {
    auto title = r.meaning.empty() ? r.text : r.text + " — " + r.meaning;
    auto text = r.text;
    recents->addAction(q(app::menu_line(title)),
                       this, [this, text] { popup_.show_card(text, Source::input, {}, false); });
  }
  if (recents->isEmpty()) recents->addAction(t("nothing_yet"))->setEnabled(false);
  menu_.addSeparator();
  auto m = c_.engine.memory();
  menu_.addAction(q(m.line))->setEnabled(false);
  if (m.held) {
    menu_.addAction(q(m.detail))->setEnabled(false);
    menu_.addAction(q(m.unload), this, [this] { c_.worker.start([e = c_.engine] { e.release(); }); });
  }
  menu_.addSeparator();
  menu_.addAction(t("menu_answer", app::language(s_.answer)))->setEnabled(false);
  menu_.addSeparator();
  menu_.addAction(t("settings_more"), this, [this] { open_settings(-1, 0); });
  menu_.addAction(t("menu_about"), this, &Shell::open_about);
  menu_.addAction(t("quit"), qApp, &QApplication::quit);
}

}  // namespace lexipeek::qt
