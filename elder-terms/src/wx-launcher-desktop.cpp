// elder-terms: A terminal application, inspired by personal computing in the 1990s.
// Copyright (c) Kouji Matsui. (@kekyo@mi.kekyo.net)
// Under MIT.
// https://github.com/kekyo/elder-terms/

#include "wx-launcher-desktop.h"
#include "connection-catalog.h"
#include "../../shared/src/settings/settings-path.h"

#include <algorithm>
#include <cctype>
#include <memory>
#include <string_view>
#include <utility>
#include <glib.h>
#include <wx/app.h>
#include <wx/artprov.h>
#include <wx/frame.h>
#include <wx/menu.h>
#include <wx/taskbar.h>
#include <wx/control.h>
#include <wx/msgdlg.h>
#include <wx/weakref.h>

#ifdef __WXGTK__
#include <gdk/gdkx.h>
#include <glib-unix.h>
#include <X11/Xlib.h>
#include <X11/keysym.h>
#endif

namespace elder_terms {

static constexpr int launcher_hotkey_id = 0x3721;
static constexpr int tray_menu_id = wxID_HIGHEST + 321;
static constexpr int hotkey_menu_id = wxID_HIGHEST + 322;
static constexpr int tray_show_id = wxID_HIGHEST + 323;
static constexpr int tray_quit_id = wxID_HIGHEST + 324;

static std::string lower_trimmed(std::string_view value) {
  const auto start = value.find_first_not_of(" \t");
  if (start == std::string_view::npos) return {};
  const auto end = value.find_last_not_of(" \t");
  std::string result(value.substr(start, end - start + 1));
  std::transform(result.begin(), result.end(), result.begin(), [](unsigned char letter) {
    return static_cast<char>(std::tolower(letter));
  });
  return result;
}

std::optional<WxLauncherHotkey> parse_wx_launcher_hotkey(const std::string &text) {
  if (text.empty()) return std::nullopt;
  WxLauncherHotkey result;
  std::size_t start = 0;
  while (start < text.size()) {
    const auto end = text.find_first_of("+-", start);
    const auto token = lower_trimmed(std::string_view(text).substr(
        start, end == std::string::npos ? end : end - start));
    if (token.empty()) return std::nullopt;
    if (end == std::string::npos) {
      if (token.size() == 1 && std::isalnum(static_cast<unsigned char>(token.front())))
        result.key = std::toupper(static_cast<unsigned char>(token.front()));
      else if (token.size() >= 2 && token.front() == 'f') {
        const auto number = token.substr(1);
        if (number.size() == 1 && number[0] >= '1' && number[0] <= '9')
          result.key = WXK_F1 + number[0] - '1';
        else if (number.size() == 2 && number[0] == '1' && number[1] >= '0' && number[1] <= '2')
          result.key = WXK_F10 + number[1] - '0';
      }
      return result.modifiers && result.key ? std::optional(result) : std::nullopt;
    }
    int modifier = 0;
    if (token == "ctrl") modifier = wxMOD_CONTROL;
    else if (token == "shift") modifier = wxMOD_SHIFT;
    else if (token == "alt") modifier = wxMOD_ALT;
    else if (token == "super") modifier = wxMOD_WIN;
    if (!modifier || (result.modifiers & modifier)) return std::nullopt;
    result.modifiers |= modifier;
    start = end + 1;
  }
  return std::nullopt;
}

struct DesktopPreferences {
  std::string mode = "window";
  std::string hotkey = "ctrl+alt+t";
};

static DesktopPreferences desktop_preferences(const std::filesystem::path &path) {
  DesktopPreferences preferences;
  std::unique_ptr<GKeyFile, decltype(&g_key_file_unref)> file(g_key_file_new(), &g_key_file_unref);
  GError *error = nullptr;
  if (!g_key_file_load_from_file(file.get(), glib_filename(path).c_str(),
                                 G_KEY_FILE_NONE, &error)) {
    const bool missing = error && error->domain == G_FILE_ERROR &&
                         error->code == G_FILE_ERROR_NOENT;
    g_clear_error(&error);
    if (!missing) preferences.hotkey.clear();
    return preferences;
  }
  auto read = [&](const char *key, std::string &target) {
    if (!g_key_file_has_key(file.get(), "general", key, nullptr)) return;
    std::unique_ptr<gchar, decltype(&g_free)> value(
        g_key_file_get_string(file.get(), "general", key, nullptr), &g_free);
    target = value ? value.get() : "";
  };
  read("startup_mode", preferences.mode);
  read("open_application", preferences.hotkey);
  return preferences;
}

class LauncherTray final : public wxTaskBarIcon {
  wxFrame &frame;
  const std::filesystem::path directory;
  const std::function<void(const std::filesystem::path &)> open_profile;

  static void reveal(wxFrame &target) {
    if (target.IsIconized()) target.Iconize(false);
    target.Show();
    target.Raise();
    target.SetFocus();
  }

  static wxString menu_label(wxString text) {
    // A terminal title is supplied by the peer. Never parse it as a shortcut.
    text.Replace("\t", " ");
    text.Replace("\n", " ");
    text.Replace("\r", " ");
    return wxControl::EscapeMnemonics(text.empty() ? wxString("elder-terms") : text);
  }

public:
  LauncherTray(wxFrame &frame, std::filesystem::path directory,
               std::function<void(const std::filesystem::path &)> open_profile)
      : frame(frame), directory(std::move(directory)), open_profile(std::move(open_profile)) {
    Bind(wxEVT_MENU, [this](wxCommandEvent &) {
      reveal(this->frame);
    }, tray_show_id);
    Bind(wxEVT_MENU, [this](wxCommandEvent &) {
      wxQueueEvent(&this->frame, new wxCommandEvent(wxEVT_MENU, wxID_PREFERENCES));
    }, wxID_PREFERENCES);
    Bind(wxEVT_MENU, [this](wxCommandEvent &) {
      wxMessageBox(_("A terminal application inspired by personal computing in the 1990s."),
                   _("About elder-terms"), wxOK | wxICON_INFORMATION, &this->frame);
    }, wxID_ABOUT);
    Bind(wxEVT_MENU, [this](wxCommandEvent &) {
      wxQueueEvent(&this->frame, new wxCommandEvent(wxEVT_MENU, wxID_EXIT));
    }, tray_quit_id);
    Bind(wxEVT_TASKBAR_LEFT_DCLICK, [this](wxTaskBarIconEvent &) {
      reveal(this->frame);
    });
  }
  wxMenu *CreatePopupMenu() override {
    auto *menu = new wxMenu();
    menu->Append(tray_show_id, _("Open elder-terms"));
    auto *profiles = new wxMenu();
    for (const auto &profile : list_connection_profiles(directory)) {
      const auto id = profiles->Append(wxID_ANY, menu_label(wxString::FromUTF8(profile.name)))->GetId();
      profiles->Bind(wxEVT_MENU, [this, path = profile.path](wxCommandEvent &) {
        if (open_profile) open_profile(path);
      }, id);
    }
    if (!profiles->GetMenuItemCount())
      profiles->Append(wxID_ANY, _("No saved connections"))->Enable(false);
    menu->AppendSubMenu(profiles, _("Connections"));
    auto *windows = new wxMenu();
    for (auto *window : wxTopLevelWindows) {
      auto *target = wxDynamicCast(window, wxFrame);
      if (!target || target == &frame || !target->IsShown() || target->IsBeingDeleted()) continue;
      const auto id = windows->Append(wxID_ANY, menu_label(target->GetTitle()))->GetId();
      // A shell may exit while its entry is still on screen.
      windows->Bind(wxEVT_MENU, [weak = wxWeakRef<wxFrame>(target)](wxCommandEvent &) {
        if (weak && !weak->IsBeingDeleted()) reveal(*weak);
      }, id);
    }
    if (!windows->GetMenuItemCount())
      windows->Append(wxID_ANY, _("No open windows"))->Enable(false);
    menu->AppendSubMenu(windows, _("Open windows"));
    menu->AppendSeparator();
    menu->Append(wxID_PREFERENCES, _("Application settings"));
    menu->Append(wxID_ABOUT, _("About elder-terms"));
    menu->AppendSeparator();
    menu->Append(tray_quit_id, _("Quit"));
    return menu;
  }
};

#ifdef __WXGTK__
static bool x11_error = false;

static int on_x11_error(Display *, XErrorEvent *) {
  x11_error = true;
  return 0;
}

static unsigned int x11_modifiers(int modifiers) {
  unsigned int result = 0;
  if (modifiers & wxMOD_CONTROL) result |= ControlMask;
  if (modifiers & wxMOD_SHIFT) result |= ShiftMask;
  if (modifiers & wxMOD_ALT) result |= Mod1Mask;
  if (modifiers & wxMOD_WIN) result |= Mod4Mask;
  return result;
}

static constexpr unsigned int x11_locks[] = {0, LockMask, Mod2Mask, LockMask | Mod2Mask};
#endif

class LauncherDesktop final : public WxLauncherDesktop {
  wxFrame &frame;
  std::unique_ptr<LauncherTray> tray;
  wxMenu *menu = nullptr;
  bool tray_on = false;
  bool hidden = false;
  bool hotkey_on = false;
  WxLauncherHotkey hotkey;

  void enable_tray() {
    if (wxTaskBarIcon::IsAvailable()) {
      const auto icon = wxArtProvider::GetIcon(wxART_EXECUTABLE_FILE, wxART_OTHER, wxSize(16, 16));
      tray_on = icon.IsOk() && tray->SetIcon(icon, _("elder-terms"));
    }
    if (!tray_on) menu->Enable(tray_menu_id, false);
    menu->Check(tray_menu_id, tray_on);
  }
#ifdef __WXGTK__
  Display *display = nullptr;
  Window root = 0;
  KeyCode keycode = 0;
  guint source = 0;
#endif

  void show() {
    frame.Show();
    frame.Raise();
    frame.SetFocus();
  }

  bool register_hotkey() {
#ifdef _WIN32
    return frame.RegisterHotKey(launcher_hotkey_id, hotkey.modifiers, hotkey.key);
#elif defined(__WXGTK__)
    if (!display || !keycode) return false;
    x11_error = false;
    const auto previous = XSetErrorHandler(on_x11_error);
    for (const auto locks : x11_locks)
      XGrabKey(display, keycode, x11_modifiers(hotkey.modifiers) | locks,
               root, True, GrabModeAsync, GrabModeAsync);
    XSync(display, False);
    XSetErrorHandler(previous);
    if (!x11_error) return true;
    x11_error = false;
    const auto cleanup_handler = XSetErrorHandler(on_x11_error);
    for (const auto locks : x11_locks)
      XUngrabKey(display, keycode, x11_modifiers(hotkey.modifiers) | locks, root);
    XSync(display, False);
    XSetErrorHandler(cleanup_handler);
    return false;
#else
    return false;
#endif
  }

  void unregister_hotkey() {
#ifdef _WIN32
    frame.UnregisterHotKey(launcher_hotkey_id);
#elif defined(__WXGTK__)
    if (!display || !keycode) return;
    for (const auto locks : x11_locks)
      XUngrabKey(display, keycode, x11_modifiers(hotkey.modifiers) | locks, root);
    XSync(display, False);
#endif
  }

#ifdef __WXGTK__
  static gboolean on_x11_readable(gint, GIOCondition condition, gpointer data) {
    auto *self = static_cast<LauncherDesktop *>(data);
    if (condition & (G_IO_ERR | G_IO_HUP)) {
      self->source = 0;
      self->hotkey_on = false;
      if (self->menu) self->menu->Enable(hotkey_menu_id, false);
      return G_SOURCE_REMOVE;
    }
    while (XPending(self->display)) {
      XEvent event;
      XNextEvent(self->display, &event);
      if (self->hotkey_on && event.type == KeyPress && event.xkey.keycode == self->keycode &&
          (event.xkey.state & (ControlMask | ShiftMask | Mod1Mask | Mod4Mask)) ==
              x11_modifiers(self->hotkey.modifiers))
        self->show();
    }
    return G_SOURCE_CONTINUE;
  }
#endif

public:
  LauncherDesktop(wxFrame &frame, wxMenuBar &bar, const std::filesystem::path &path,
                  std::function<void(const std::filesystem::path &)> open_profile)
      : frame(frame) {
    if (wxTaskBarIcon::IsAvailable()) {
      tray = std::make_unique<LauncherTray>(frame, path.parent_path() / "connections",
                                            std::move(open_profile));
      if (!tray->IsOk()) tray.reset();
    }
    const auto preferences = desktop_preferences(path);
    const auto selected = parse_wx_launcher_hotkey(preferences.hotkey);
    if (selected) {
      hotkey = *selected;
#ifdef __WXGTK__
      if (GDK_IS_X11_DISPLAY(gdk_display_get_default())) {
        display = XOpenDisplay(nullptr);
        if (display) {
          root = DefaultRootWindow(display);
          const auto keysym = hotkey.key >= WXK_F1 && hotkey.key <= WXK_F12
              ? static_cast<KeySym>(XK_F1 + hotkey.key - WXK_F1)
              : static_cast<KeySym>(hotkey.key);
          keycode = XKeysymToKeycode(display, keysym);
          if (keycode)
            source = g_unix_fd_add(ConnectionNumber(display),
                static_cast<GIOCondition>(G_IO_IN | G_IO_HUP | G_IO_ERR),
                on_x11_readable, this);
        }
      }
#endif
      hotkey_on = register_hotkey();
    }
    if (tray || hotkey_on) {
      menu = new wxMenu();
      if (tray) {
        menu->AppendCheckItem(tray_menu_id, _("Show in system tray"));
        if (preferences.mode == "tray" || preferences.mode == "window_and_tray")
          enable_tray();
        frame.Bind(wxEVT_MENU, [this](wxCommandEvent &) {
          if (tray_on) {
            tray->RemoveIcon();
            tray_on = false;
          } else {
            enable_tray();
          }
          menu->Check(tray_menu_id, tray_on);
          if (!tray_on) show();
        }, tray_menu_id);
      }
      if (hotkey_on) {
        menu->AppendCheckItem(hotkey_menu_id, _("Global shortcut"));
        menu->Check(hotkey_menu_id, true);
        frame.Bind(wxEVT_MENU, [this](wxCommandEvent &) {
          if (hotkey_on) {
            unregister_hotkey();
            hotkey_on = false;
          } else {
            hotkey_on = register_hotkey();
            if (!hotkey_on) menu->Enable(hotkey_menu_id, false);
          }
          menu->Check(hotkey_menu_id, hotkey_on);
        }, hotkey_menu_id);
      }
      bar.Append(menu, _("Desktop"));
    }
    hidden = (preferences.mode == "tray" && hide_on_close()) ||
             (preferences.mode == "background" && hotkey_on);
#ifdef _WIN32
    frame.Bind(wxEVT_HOTKEY, [this](wxKeyEvent &) {
      if (hotkey_on) show();
    }, launcher_hotkey_id);
#endif
  }

  ~LauncherDesktop() override {
    if (hotkey_on) unregister_hotkey();
#ifdef __WXGTK__
    if (source) g_source_remove(source);
    if (display) XCloseDisplay(display);
#endif
    if (tray_on) tray->RemoveIcon();
  }

  bool start_hidden() const override { return hidden; }

  bool hide_on_close() const override {
    return tray_on && tray && tray->IsIconInstalled() && wxTaskBarIcon::IsAvailable();
  }
};

std::unique_ptr<WxLauncherDesktop> create_wx_launcher_desktop(
    wxFrame &frame, wxMenuBar &bar, const std::filesystem::path &global_path,
    std::function<void(const std::filesystem::path &)> open_profile) {
  return std::make_unique<LauncherDesktop>(frame, bar, global_path, std::move(open_profile));
}

} // namespace elder_terms
