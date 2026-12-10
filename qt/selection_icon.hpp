// The icon at a new selection (Card → Opening, mac SelectionIcon): after a drag or a double click in another app the
// selection is read (UI Automation, never the clipboard) and a small icon appears by the cursor; a click opens the card.
// Beside it, by the setting, the core's line (spec M12): the button's text.
#pragma once
#include <QFutureWatcher>
#include <QTimer>
#include <QToolButton>
#include "lexipeek/session.hpp"
#include "platform.hpp"

namespace lexipeek::qt {

class CoreClient;

class SelectionIcon : public QToolButton {
  Q_OBJECT
 public:
  explicit SelectionIcon(CoreClient &client);
  void set_enabled(bool on, std::vector<std::string> off_apps);

  // The AI key, as the card's: the line beside the icon is what the card opens on.
  std::function<std::string()> key = [] { return std::string(); };

 signals:
  void open(const platform::Selected &s);

 private:
  void input(platform::Input i);
  void show_at(const platform::Selected &s, QPoint at);
  void close_icon();
  void draw(const app::PeekView &v);
  void live(const app::PeekView &v);  // the core's life of this view: its seconds from now, none while the line runs
  app::Peeker peeker_;
  QTimer poll_;
  QPoint down_at_, up_at_;
  qint64 last_up_ = 0;
  QTimer hide_;
  QFutureWatcher<std::optional<platform::Selected>> reading_;
  platform::Selected found_;
  std::vector<std::string> off_apps_;
};

}  // namespace lexipeek::qt
