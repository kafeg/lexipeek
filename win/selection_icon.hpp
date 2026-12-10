// The icon at a new selection (Card → Opening, qt/selection_icon, mac SelectionIcon): after a drag or a double click in
// another app the selection is read (UI Automation, never the clipboard) and a small icon appears by the cursor; a click
// opens the card. Beside it, by the setting, the core's line (spec M12).
#pragma once
#include <atomic>
#include <functional>
#include <string>
#include <vector>
#include "core_client.hpp"
#include "lexipeek/session.hpp"
#include "lexipeek/os.hpp"
#include "ui.hpp"

namespace lexipeek::win {

class SelectionIcon {
 public:
  explicit SelectionIcon(CoreClient &client);
  void set_enabled(bool on, std::vector<std::string> off_apps);
  std::function<void(const os::Selected &)> open;
  // The AI key, as the card's: the line beside the icon is what the card opens on.
  std::function<std::string()> key = [] { return std::string(); };
  // Settings → Appearance, as every other window takes it: the panel is not left on the system's theme.
  std::function<xaml::ElementTheme()> theme = [] { return xaml::ElementTheme::Default; };
  xaml::Window window{nullptr};

 private:
  void input(os::Input i);
  void show_at(const os::Selected &s, POINT at);
  void close();
  void draw(const app::PeekView &v);
  void live(const app::PeekView &v);  // the core's life of this view: its seconds from now, none while the line runs
  void place();
  CoreClient &c_;
  app::Peeker peeker_;
  POINT down_at_{}, up_at_{}, at_{};
  ULONGLONG last_up_ = 0;
  winrt::Microsoft::UI::Dispatching::DispatcherQueueTimer hide_{nullptr}, read_{nullptr}, poll_{nullptr};
  std::atomic<bool> reading_ = false;
  os::Selected found_;
  std::vector<std::string> off_apps_;
};

}  // namespace lexipeek::win
