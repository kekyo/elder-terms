// elder-terms: A terminal application, inspired by personal computing in the 1990s.
// Copyright (c) Kouji Matsui. (@kekyo@mi.kekyo.net)
// Under MIT.
// https://github.com/kekyo/elder-terms/

#pragma once

#include <filesystem>
#include <functional>
#include <string>

class wxFrame;
class wxWindow;
class wxString;

namespace elder_terms {

struct SettingsStore;
struct RemoteConnectionProfile;

/**
 * Creates the connection list and local settings editor.
 * @param root Configuration directory containing global.ini and connections/.
 * An empty path selects the user's configuration directory.
 * @param connect_local Opens a shell and returns whether startup succeeded.
 * @param connect_remote Opens a saved profile or an unsaved remote draft.
 * @return A wx-owned frame shown unless a configured desktop action can reveal it.
 */
wxFrame *create_local_launcher(const std::filesystem::path &root,
    std::function<bool(const SettingsStore &)> connect_local,
    std::function<bool(const RemoteConnectionProfile &)> connect_remote);

/** Starts a local session with the source path, empty for a new unsaved draft. */
using WxLocalProfileOpener = std::function<bool(const SettingsStore &, const std::filesystem::path &)>;

/** Creates the launcher with a path-aware terminal callback for runtime settings. */
wxFrame *create_profile_launcher(const std::filesystem::path &root, WxLocalProfileOpener connect_local,
    std::function<bool(const RemoteConnectionProfile &)> connect_remote);

/**
 * Opens one saved connection through an existing launcher.
 * @param launcher The profile launcher returned by create_profile_launcher.
 * @param key Saved connection name or persistent UUID.
 * @param by_id Whether key is a persistent UUID instead of a name.
 * @return True when the saved profile was found and its window opened.
 */
bool open_wx_launcher_saved_connection(wxFrame &launcher, const std::string &key, bool by_id);

/**
 * Records the successful start of the local control socket.
 * @param launcher Resident launcher owning the control server.
 */
void wx_launcher_control_started(wxFrame &launcher);

/**
 * Formats the version and availability of desktop integration.
 * @param parent Launcher window, or null for a standalone preferences dialog.
 * @returns Localized information for the About page and menu.
 */
wxString wx_launcher_information(wxWindow *parent);

/** Binds the connection editor to one running session. */
struct WxRuntimeEditor {
  /** Session whose closure also dismisses the editor. */
  wxFrame &owner;
  /** Initial settings, including changes applied without saving. */
  const SettingsStore &initial;
  /** Empty if the connection has no persistent profile. */
  std::filesystem::path path;
  /** Applies the candidate and saves if requested. Returns a diagnostic on failure. */
  std::function<std::string(const SettingsStore &, bool)> apply;
};

/** @returns A visible editor for the supplied live session. */
wxFrame *show_runtime_editor(WxRuntimeEditor editor);

} // namespace elder_terms
