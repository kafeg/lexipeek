#include "pch.h"
#include "selection_icon.hpp"
#include <commctrl.h>
#include <algorithm>
#include <cmath>
#include <thread>
#include "lexipeek/app.hpp"
#include "resource.h"

namespace lexipeek::win {

namespace controls = xaml::Controls;

namespace {
constexpr int size = 28;  // DIPs

#pragma comment(lib, "comctl32.lib")

// No minimum size (a XAML window is at least ~136 × 39 px otherwise).
LRESULT CALLBACK tiny(HWND h, UINT m, WPARAM w, LPARAM l, UINT_PTR, DWORD_PTR) {
  if (m == WM_GETMINMAXINFO) {
    auto r = DefSubclassProc(h, m, w, l);
    reinterpret_cast<MINMAXINFO *>(l)->ptMinTrackSize = {1, 1};
    return r;
  }
  return DefSubclassProc(h, m, w, l);
}

bool ours(POINT p) {
  DWORD pid = 0;
  GetWindowThreadProcessId(GetAncestor(WindowFromPoint(p), GA_ROOT), &pid);
  return pid == GetCurrentProcessId();
}

}  // namespace

SelectionIcon::SelectionIcon(CoreClient &client) : c_(client), peeker_(app::Peeker::make(client.engine)) {
  auto q = winrt::Microsoft::UI::Dispatching::DispatcherQueue::GetForCurrentThread();
  hide_ = q.CreateTimer();
  hide_.IsRepeating(false);
  hide_.Interval(std::chrono::seconds(4));
  hide_.Tick([this](auto &&, auto &&) { close(); });
  poll_ = q.CreateTimer();
  poll_.Interval(std::chrono::milliseconds(40));
  poll_.Tick([this](auto &&, auto &&) {
    if (peeker_.poll()) {
      auto v = peeker_.view();
      draw(v);
      if (!v.pending && !v.line.empty()) {
        hide_.Stop();
        hide_.Interval(std::chrono::seconds(8));
        hide_.Start();
      }
    }
    if (!peeker_.busy()) poll_.Stop();
  });
  // The app updates its selection after the mouse-up; read off the window's thread (an app may take a while to answer).
  read_ = q.CreateTimer();
  read_.IsRepeating(false);
  read_.Interval(std::chrono::milliseconds(60));
  read_.Tick([this](auto &&, auto &&) {
    if (reading_.exchange(true)) return;
    std::thread([this] {
      auto s = os::selection();
      c_.ui([this, s] {
        reading_ = false;
        if (s) show_at(*s, up_at_);
      });
    }).detach();
  });
}

void SelectionIcon::set_enabled(bool on, std::vector<std::string> off_apps) {
  off_apps_ = std::move(off_apps);
  close();
  os::watch_input(on ? std::function<void(os::Input)>([this](os::Input i) { input(i); }) : nullptr);
}

void SelectionIcon::input(os::Input i) {
  POINT at{};
  GetCursorPos(&at);
  if (i == os::Input::down) {
    down_at_ = at;
    if (!ours(at)) close();
    return;
  }
  if (i == os::Input::other) return close();
  // Up: a drag or a double click in another app is a new selection.
  auto now = GetTickCount64();
  bool twice = now - last_up_ < GetDoubleClickTime();
  last_up_ = now;
  bool dragged = std::abs(at.x - down_at_.x) + std::abs(at.y - down_at_.y) > 6;
  // A drag on a window of ours (moving the card) is not a selection in another app.
  if (!(dragged || twice) || os::front_is_mine() || ours(at) || ours(down_at_)) return;
  if (std::find(off_apps_.begin(), off_apps_.end(), os::front_app()) != off_apps_.end()) return;
  up_at_ = at;
  read_.Stop();
  read_.Start();
}

// A small button with the app's glyph by the cursor, above it, its line beside the glyph; it takes no focus.
void SelectionIcon::show_at(const os::Selected &s, POINT at) {
  found_ = s;
  at_ = at;
  peeker_.set_key(key());
  peeker_.ask(s.text);
  if (!window) {
    window = xaml::Window();
    auto aw = window.AppWindow();
    // A context menu's frame: none.
    auto p = winrt::Microsoft::UI::Windowing::OverlappedPresenter::CreateForContextMenu();
    p.IsAlwaysOnTop(true);
    aw.SetPresenter(p);
    aw.IsShownInSwitchers(false);
    aw.Title(L"LexiPeek");
    auto h = hwnd(window);
    SetWindowLongPtrW(h, GWL_EXSTYLE, GetWindowLongPtrW(h, GWL_EXSTYLE) | WS_EX_NOACTIVATE);
    SetWindowSubclass(h, tiny, 1, 0);
    os::round(h);
    double scale = GetDpiForWindow(h) / 96.0;
    auto root = load(LR"(<Grid Background="{ThemeResource SolidBackgroundFillColorQuarternaryBrush}">
  <Button x:Name="Open" MinWidth="28" Height="28" Padding="4" HorizontalAlignment="Left" Background="Transparent" BorderThickness="0">
    <StackPanel Orientation="Horizontal" Spacing="6">
      <Image x:Name="Icon" Width="20" Height="20"/>
      <TextBlock x:Name="Line" VerticalAlignment="Center" MaxWidth="320" TextTrimming="CharacterEllipsis" Visibility="Collapsed"/>
    </StackPanel>
  </Button>
</Grid>)");
    auto open_button = part<controls::Button>(root, L"Open");
    controls::ToolTipService::SetToolTip(open_button, winrt::box_value(tr("lookup_service")));
    open_button.Click([this](auto &&, auto &&) {
      close();
      if (open) open(found_);
    });
    window.Content(root);
    window.Closed([this](auto &&, auto &&) { window = nullptr; });
  }
  // The tray's glyph (the Mac's button shows its menu-bar one) in the theme's colour.
  auto root = window.Content().as<xaml::FrameworkElement>();
  root.RequestedTheme(theme());
  int px = static_cast<int>(std::lround(20 * GetDpiForWindow(hwnd(window)) / 96.0));
  part<controls::Image>(root, L"Icon").Source(icon_image(px, root.ActualTheme() == xaml::ElementTheme::Dark ? IDI_TRAY_WHITE : IDI_TRAY_BLACK));
  draw({});
  window.AppWindow().Show(false);
  hide_.Stop();
  hide_.Interval(std::chrono::seconds(4));
  hide_.Start();
  poll_.Start();
}

// The icon alone, or with its line (cut at the end, the whole line in its tooltip; "…" dimmed while it is translated).
void SelectionIcon::draw(const app::PeekView &v) {
  if (!window) return;
  auto root = window.Content().as<xaml::FrameworkElement>();
  auto line = part<controls::TextBlock>(root, L"Line");
  auto text = v.pending ? std::string("…") : v.line;
  line.Text(h(text));
  line.Opacity(v.pending ? 0.6 : 1.0);
  line.Visibility(text.empty() ? xaml::Visibility::Collapsed : xaml::Visibility::Visible);
  auto open_button = part<controls::Button>(root, L"Open");
  open_button.Padding(text.empty() ? xaml::Thickness{4, 4, 4, 4} : xaml::Thickness{4, 4, 10, 4});
  controls::ToolTipService::SetToolTip(open_button, winrt::box_value(v.pending || text.empty() ? tr("lookup_service") : h(text)));
  place();
}

// Sized to its content, right of the cursor and above it, inside the work area.
void SelectionIcon::place() {
  auto root = window.Content().as<xaml::FrameworkElement>();
  root.Measure({INFINITY, INFINITY});
  double scale = GetDpiForWindow(hwnd(window)) / 96.0;
  auto w = static_cast<int32_t>(std::lround(std::max<double>(size, std::ceil(root.DesiredSize().Width)) * scale));
  auto ht = static_cast<int32_t>(std::lround(size * scale));
  auto aw = window.AppWindow();
  aw.ResizeClient({w, ht});
  MONITORINFO mi{};
  mi.cbSize = sizeof mi;
  GetMonitorInfoW(MonitorFromPoint(at_, MONITOR_DEFAULTTONEAREST), &mi);
  auto g = mi.rcWork;
  auto sz = aw.Size();
  aw.Move({std::max<int>(g.left, std::min<int>(at_.x + static_cast<int>(8 * scale), g.right - sz.Width)),
           std::max<int>(at_.y - static_cast<int>(10 * scale) - sz.Height, g.top)});
}

void SelectionIcon::close() {
  if (hide_) hide_.Stop();
  if (poll_) poll_.Stop();
  peeker_.cancel();
  if (window) window.AppWindow().Hide();
}

}  // namespace lexipeek::win
