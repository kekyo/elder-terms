// elder-terms: A terminal application, inspired by personal computing in the 1990s.
// Copyright (c) Kouji Matsui. (@kekyo@mi.kekyo.net)
// Under MIT.
// https://github.com/kekyo/elder-terms/

#include "wx-launcher-desktop.h"
#include "connection-catalog.h"
#include <wx/defs.h>
#ifdef __WXGTK__
#include "connection-repository.h"
#include "hotkey-backend.h"
#include "tray-backend.h"
#include "hotkey-setup.h"
#endif
#include "control-server.h"
#include "../../shared/src/settings/settings-path.h"
#include "../../elder-terms-terminal/src/wx/terminal-dispatcher.h"

#include <elder-terms/settings.h>

#include <algorithm>
#include <cctype>
#include <memory>
#include <iostream>
#include <cstdint>
#include <string_view>
#include <utility>
#include <cstdlib>
#include <glib.h>
#include <wx/app.h>
#include <wx/artprov.h>
#include <wx/frame.h>
#include <wx/menu.h>
#include <wx/taskbar.h>
#include <wx/control.h>
#include <wx/msgdlg.h>
#include <wx/weakref.h>

namespace elder_terms {

class LauncherDesktop;
static LauncherDesktop *current_desktop = nullptr;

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

#ifdef __WXGTK__
struct ConnectionHotkeyTarget {
  std::string id;
  std::filesystem::path path;
  std::string name;
  KeyBinding binding;
};

static std::vector<HotkeyAction> load_hotkey_actions(
    const std::filesystem::path &global_path,
    std::vector<ConnectionHotkeyTarget> &targets) {
  targets.clear();
  std::vector<HotkeyAction> actions;
  const auto directory = global_path.parent_path() / "connections";
  for (const auto &profile : list_connection_profiles(directory)) {
    const auto loaded = load_connection_profile(profile.path);
    if (!loaded.loaded) continue;
    const auto binding = general_open_connection_hotkey(loaded.store);
    if (!binding) continue;
    const auto duplicate = std::find_if(targets.begin(), targets.end(),
        [&](const ConnectionHotkeyTarget &target) {
          return key_bindings_equal(target.binding, *binding);
        });
    if (duplicate != targets.end()) {
      std::cerr << "Warning: connection hotkey "
                << general_open_connection_hotkey_text(loaded.store)
                << " is assigned to both " << duplicate->path.filename().string()
                << " and " << profile.name << "; using the first connection\n";
      continue;
    }
    const auto id = "open-connection-" + std::to_string(targets.size());
    targets.push_back({id, profile.path, profile.name, *binding});
    actions.push_back({id, "Open connection " + profile.name, *binding});
  }
  const auto global = load_global_settings(global_path, 12.0);
  const auto application = application_open_hotkey(global.store);
  if (application) {
    const auto collision = std::find_if(targets.begin(), targets.end(),
        [&](const ConnectionHotkeyTarget &target) {
          return key_bindings_equal(target.binding, *application);
        });
    if (collision == targets.end())
      actions.push_back({"open-application", "Open elder-terms", *application});
    else
      std::cerr << "Warning: application hotkey conflicts with connection "
                << collision->path.filename().string() << "; using the connection\n";
  }
  return actions;
}
#endif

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

#ifdef __WXGTK__
static ExternalHotkeyCommandResult run_hotkey_setup_command(
    const std::vector<std::string> &command) {
  std::vector<gchar *> arguments;
  for (const auto &part : command)
    arguments.push_back(const_cast<gchar *>(part.c_str()));
  arguments.push_back(nullptr);
  gint status = 0;
  GError *error = nullptr;
  gchar *output = nullptr;
  const bool launched = g_spawn_sync(nullptr, arguments.data(), nullptr,
      static_cast<GSpawnFlags>(G_SPAWN_SEARCH_PATH | G_SPAWN_STDERR_TO_DEV_NULL),
      nullptr, nullptr, &output, nullptr, &status, &error);
  bool succeeded = false;
  if (launched) succeeded = g_spawn_check_wait_status(status, &error);
  const std::string text = output ? output : "";
  g_free(output);
  g_clear_error(&error);
  return {succeeded, text};
}

static ExternalHotkeySetupEnvironment hotkey_setup_environment() {
  const auto value = [](const char *name) {
    const auto *raw = g_getenv(name);
    return raw ? std::string(raw) : std::string();
  };
  std::vector<std::filesystem::path> config_dirs;
  const auto configured_dirs = value("XDG_CONFIG_DIRS");
  const auto directories = configured_dirs.empty() ? std::string("/etc/xdg") : configured_dirs;
  std::size_t start = 0;
  while (start < directories.size()) {
    const auto end = directories.find(':', start);
    const auto directory = directories.substr(start, end - start);
    if (!directory.empty() && directory.front() == '/') config_dirs.emplace_back(directory);
    if (end == std::string::npos) break;
    start = end + 1;
  }
  config_dirs.emplace_back("/etc");
  return {
      .wayland = !value("WAYLAND_DISPLAY").empty() ||
          g_ascii_strcasecmp(value("XDG_SESSION_TYPE").c_str(), "wayland") == 0,
      .config_home = g_get_user_config_dir(),
      .home = g_get_home_dir(),
      .config_dirs = std::move(config_dirs),
      .sway_socket = value("SWAYSOCK"),
      .labwc_pid = value("LABWC_PID"),
  };
}
#endif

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

class LauncherDesktop final : public WxLauncherDesktop {
  wxFrame &frame;
  const std::filesystem::path global_path;
  const std::function<void(const std::filesystem::path &)> open_profile;
  std::unique_ptr<LauncherTray> tray;
  wxMenu *menu = nullptr;
  bool tray_on = false;
  bool tray_requested = false;
  bool hidden = false;
  bool hotkey_on = false;
  WxLauncherHotkey hotkey;
#ifdef __WXGTK__
  std::shared_ptr<TerminalDispatcher> dispatcher = terminal_dispatcher();
  GApplication *application = nullptr;
  HotkeyBackendState *backend = nullptr;
  std::vector<ConnectionHotkeyTarget> targets;
  std::vector<HotkeyAction> actions;
  bool hotkey_warning_shown = false;
  TrayBackendState *tray_backend = nullptr;
  std::vector<std::pair<std::string, wxWeakRef<wxFrame>>> windows;
#endif

  void enable_tray() {
    tray_requested = true;
#ifdef __WXGTK__
    if (tray_backend) return;
    if (!application || !g_application_get_is_registered(application)) return;
    tray_backend = create_tray_backend({
        .application = application,
        .dispatcher = &dispatcher->dispatcher,
        .identifier = "elder-terms-wx",
        .title = "elder-terms",
        .icon_name = "elder-terms",
        .callbacks = {
            .activate = [this](const TrayActivationContext &) { show(); },
            .application_settings = [this]() {
              wxQueueEvent(&frame, new wxCommandEvent(wxEVT_MENU, wxID_PREFERENCES));
            },
            .about = [this]() {
              wxQueueEvent(&frame, new wxCommandEvent(wxEVT_MENU, wxID_ABOUT));
            },
            .quit = [this]() {
              wxQueueEvent(&frame, new wxCommandEvent(wxEVT_MENU, wxID_EXIT));
            },
            .open_connection = [this](const std::string &key, const TrayActivationContext &) {
              if (open_profile) open_profile(std::filesystem::path(key));
            },
            .show_window = [this](const std::string &key, const TrayActivationContext &) {
              const auto found = std::find_if(windows.begin(), windows.end(),
                  [&](const auto &entry) { return entry.first == key; });
              if (found != windows.end() && found->second &&
                  !found->second->IsBeingDeleted()) {
                auto &window = *found->second;
                if (window.IsIconized()) window.Iconize(false);
                window.Show(); window.Raise(); window.SetFocus();
              }
            },
            .availability_changed = [this](TrayBackendAvailabilityState state) {
              tray_on = state == TrayBackendAvailabilityState::available;
              if (menu && menu->FindItem(tray_menu_id)) menu->Check(tray_menu_id, tray_on);
            },
        },
    });
    refresh();
    refresh_windows();
    return;
#endif
    if (wxTaskBarIcon::IsAvailable()) {
      const auto icon = wxArtProvider::GetIcon(wxART_EXECUTABLE_FILE, wxART_OTHER, wxSize(16, 16));
      tray_on = icon.IsOk() && tray->SetIcon(icon, _("elder-terms"));
    }
    if (!tray_on) menu->Enable(tray_menu_id, false);
    menu->Check(tray_menu_id, tray_on);
  }

  void disable_tray() {
    tray_requested = false;
#ifdef __WXGTK__
    destroy_tray_backend(tray_backend);
    tray_backend = nullptr;
    tray_on = false;
#else
    if (tray_on && tray) tray->RemoveIcon();
    tray_on = false;
#endif
  }
  void show() {
    frame.Show();
    frame.Raise();
    frame.SetFocus();
  }

  bool register_hotkey() {
#ifdef _WIN32
    return frame.RegisterHotKey(launcher_hotkey_id, hotkey.modifiers, hotkey.key);
#elif defined(__WXGTK__)
    if (!backend) return false;
    replace_hotkey_actions(backend, actions);
    return !actions.empty();
#else
    return false;
#endif
  }

  void unregister_hotkey() {
#ifdef _WIN32
    frame.UnregisterHotKey(launcher_hotkey_id);
#elif defined(__WXGTK__)
    if (backend) replace_hotkey_actions(backend, {});
#endif
  }

public:
  LauncherDesktop(wxFrame &frame, wxMenuBar &bar, const std::filesystem::path &path,
                  std::function<void(const std::filesystem::path &)> open_profile)
      : frame(frame), global_path(path), open_profile(std::move(open_profile)) {
#ifndef __WXGTK__
    if (wxTaskBarIcon::IsAvailable()) {
      tray = std::make_unique<LauncherTray>(frame, path.parent_path() / "connections",
                                            this->open_profile);
      if (!tray->IsOk()) tray.reset();
    }
#endif
    const auto preferences = desktop_preferences(path);
#ifdef __WXGTK__
    actions = load_hotkey_actions(path, targets);
    application = g_application_new("net.kekyo.elder-terms.wx", G_APPLICATION_DEFAULT_FLAGS);
    GError *registration_error = nullptr;
    if (!g_application_register(application, nullptr, &registration_error)) {
      std::cerr << "Global desktop registration failed: "
                << (registration_error ? registration_error->message : "unknown error") << '\n';
      g_clear_error(&registration_error);
    } else {
      backend = create_hotkey_backend({
          .application = application,
          .dispatcher = &dispatcher->dispatcher,
          .activated = [this](const std::string &id, const HotkeyActivationContext &) {
            if (id == "open-application") { show(); return; }
            const auto target = std::find_if(targets.begin(), targets.end(),
                [&](const ConnectionHotkeyTarget &item) { return item.id == id; });
            if (target != targets.end() && this->open_profile) this->open_profile(target->path);
          },
          .registration_failed = [this]() {
            if (backend && !hotkey_warning_shown) {
              const auto result = setup_hotkeys();
              if (!result.success && !result.pending) {
                hotkey_warning_shown = true;
                std::cerr << "Automatic hotkey setup failed: " << result.message << '\n';
              }
            }
          },
          .detection_completed = [](HotkeyBackendKind) {},
      }, actions);
    }
    hotkey_on = backend && !actions.empty();
    if (backend && hotkey_registration_status(backend).failed)
      (void)setup_hotkeys();
#else
    const auto selected = parse_wx_launcher_hotkey(preferences.hotkey);
    if (selected) {
      hotkey = *selected;
      hotkey_on = register_hotkey();
    }
#endif
#ifdef __WXGTK__
    const bool tray_control_available = true;
#else
    const bool tray_control_available = static_cast<bool>(tray);
#endif
    if (tray_control_available || hotkey_on) {
      menu = new wxMenu();
      if (tray_control_available) {
        menu->AppendCheckItem(tray_menu_id, _("Show in system tray"));
        if (preferences.mode == "tray" || preferences.mode == "window_and_tray")
          enable_tray();
        frame.Bind(wxEVT_MENU, [this](wxCommandEvent &) {
          if (tray_requested || tray_on) {
            disable_tray();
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
#ifdef __WXGTK__
    current_desktop = this;
#endif
#ifdef _WIN32
    frame.Bind(wxEVT_HOTKEY, [this](wxKeyEvent &) {
      if (hotkey_on) show();
    }, launcher_hotkey_id);
#endif
  }

  ~LauncherDesktop() override {
#ifdef __WXGTK__
    if (current_desktop == this) current_desktop = nullptr;
    disable_tray();
#endif
    if (hotkey_on) unregister_hotkey();
#ifdef __WXGTK__
    destroy_hotkey_backend(backend);
    if (application) g_object_unref(application);
#endif
#ifndef __WXGTK__
    if (tray_on) tray->RemoveIcon();
#endif
  }

  bool start_hidden() const override { return hidden; }

  void refresh() override {
#ifdef __WXGTK__
    const auto next = load_hotkey_actions(global_path, targets);
    const bool changed = actions.size() != next.size() ||
        !std::equal(actions.begin(), actions.end(), next.begin(),
            [](const HotkeyAction &left, const HotkeyAction &right) {
              return left.id == right.id && left.description == right.description &&
                  key_bindings_equal(left.binding, right.binding);
            });
    actions = next;
    if (changed && hotkey_on && backend) {
      if (hotkey_backend_kind(backend) == HotkeyBackendKind::portal) {
        const auto environment = hotkey_setup_environment();
        if (environment.wayland)
          (void)unsetup_external_hotkeys(environment, run_hotkey_setup_command);
      }
      replace_hotkey_actions(backend, actions);
      if (actions.empty()) (void)setup_hotkeys();
    }
    if (tray_backend) {
      std::vector<TrayConnectionItem> connections;
      for (const auto &profile : list_connection_profiles(global_path.parent_path() / "connections")) {
        const auto loaded = load_connection_profile(profile.path);
        if (!loaded.loaded) continue;
        const auto kind = general_connection_kind(loaded.store);
        std::string kind_text;
        switch (kind) {
          case ConnectionKind::local_shell: kind_text = "Local"; break;
          case ConnectionKind::ssh: kind_text = "SSH"; break;
          case ConnectionKind::telnet: kind_text = "TELNET"; break;
          case ConnectionKind::serial: kind_text = "Serial"; break;
          case ConnectionKind::sftp: kind_text = "SFTP"; break;
          case ConnectionKind::ftp: kind_text = "FTP"; break;
          case ConnectionKind::webdav: kind_text = "WebDAV"; break;
          case ConnectionKind::http: kind_text = "HTTP"; break;
          case ConnectionKind::smb: kind_text = "SMB"; break;
          case ConnectionKind::nfs: kind_text = "NFS"; break;
        }
        connections.push_back({glib_filename(profile.path), profile.name + " — " + kind_text,
            general_open_connection_hotkey_text(loaded.store),
            general_connection_icon(loaded.store)});
      }
      update_tray_connections(tray_backend, std::move(connections));
    }
    if (menu && menu->FindItem(hotkey_menu_id)) {
      menu->Enable(hotkey_menu_id, backend && !actions.empty());
      menu->Check(hotkey_menu_id, hotkey_on && !actions.empty());
    }
#endif
  }

  std::string hotkey_status_text() const override {
#ifdef __WXGTK__
    if (!backend) return "Global shortcuts: unavailable";
    const auto status = hotkey_registration_status(backend);
    if (status.configured == 0) return "Global shortcuts: none configured";
    const char *transport = status.kind == HotkeyBackendKind::x11 ? "X11" :
        status.kind == HotkeyBackendKind::portal ? "GlobalShortcuts portal" : "unavailable";
    if (status.pending) return std::string("Global shortcuts: ") + transport + " (pending)";
    if (status.failed || status.registered != status.configured)
      return std::string("Global shortcuts: ") + transport + " (registration failed)";
    return std::string("Global shortcuts: ") + transport;
#else
    return hotkey_on ? "Global shortcuts: native desktop" : "Global shortcuts: unavailable";
#endif
  }

  ControlReply setup_hotkeys() {
#ifdef __WXGTK__
    if (!backend) return {false, true, "Hotkey backend is starting"};
    const auto status = hotkey_registration_status(backend);
    const auto environment = hotkey_setup_environment();
    if (status.configured == 0) {
      if (environment.wayland) {
        const auto result = unsetup_external_hotkeys(environment, run_hotkey_setup_command);
        return {result.success, false, result.message};
      }
      return {true, false, "No hotkeys are configured"};
    }
    if (status.pending) return {false, true, "Hotkey registration is still in progress"};
    if (!status.failed && status.registered == status.configured)
      return {true, false, status.kind == HotkeyBackendKind::x11 ?
          "X11 hotkeys are registered" : "GlobalShortcuts portal hotkeys are registered"};
    if (!environment.wayland)
      return {false, false, "X11 could not register all configured hotkeys"};
    std::vector<ExternalHotkeyCommand> commands;
    for (const auto &action : actions) {
      std::vector<std::string> arguments{"etctl"};
      if (action.id == "open-application") arguments.push_back("open-application");
      else {
        const auto target = std::find_if(targets.begin(), targets.end(),
            [&](const ConnectionHotkeyTarget &item) { return item.id == action.id; });
        if (target == targets.end())
          return {false, false, "A configured connection hotkey has no target"};
        arguments.push_back("open-connection");
        arguments.push_back(target->name);
      }
      commands.push_back({action.binding, std::move(arguments)});
    }
    const auto result = setup_external_hotkeys(environment, commands, run_hotkey_setup_command);
    return {result.success, false, result.message};
#else
    return hotkey_on ? ControlReply{true, false, "Native hotkeys are registered"} :
        ControlReply{false, false, "No native hotkeys are registered"};
#endif
  }

  bool hide_on_close() const override {
#ifdef __WXGTK__
    return tray_requested && tray_on && tray_backend &&
        tray_backend_availability(tray_backend) == TrayBackendAvailabilityState::available;
#else
    return tray_on && tray && tray->IsIconInstalled() && wxTaskBarIcon::IsAvailable();
#endif
  }

  void refresh_windows() {
#ifdef __WXGTK__
    if (!tray_backend) return;
    std::vector<wxFrame *> visible;
    for (auto *candidate : wxTopLevelWindows) {
      auto *window = wxDynamicCast(candidate, wxFrame);
      if (window && window != &frame && !window->IsBeingDeleted() &&
          window->GetName() == "elder-terms-terminal") visible.push_back(window);
    }
    windows.clear();
    std::vector<TrayWindowItem> items;
    for (std::size_t index = 0; index < visible.size(); ++index) {
      auto *window = visible[index];
      const auto title = std::string(window->GetTitle().utf8_string());
      const auto name = title.empty() ? std::string("Terminal") : title;
      std::size_t total = 0, ordinal = 0;
      for (std::size_t compare = 0; compare < visible.size(); ++compare)
        if (visible[compare]->GetTitle() == window->GetTitle()) {
          ++total;
          if (compare <= index) ++ordinal;
        }
      const auto id = std::to_string(reinterpret_cast<std::uintptr_t>(window));
      windows.emplace_back(id, wxWeakRef<wxFrame>(window));
      items.push_back({id, total > 1 ? name + " #" + std::to_string(ordinal) : name,
                       "default", window->IsShown()});
    }
    update_tray_windows(tray_backend, std::move(items));
#endif
  }
};

void refresh_wx_launcher_desktop_windows() {
  if (current_desktop) current_desktop->refresh_windows();
}

ControlReply setup_wx_launcher_hotkeys() {
  return current_desktop ? current_desktop->setup_hotkeys() :
      ControlReply{false, true, "The launcher is starting"};
}

std::unique_ptr<WxLauncherDesktop> create_wx_launcher_desktop(
    wxFrame &frame, wxMenuBar &bar, const std::filesystem::path &global_path,
    std::function<void(const std::filesystem::path &)> open_profile) {
  return std::make_unique<LauncherDesktop>(frame, bar, global_path, std::move(open_profile));
}

} // namespace elder_terms
