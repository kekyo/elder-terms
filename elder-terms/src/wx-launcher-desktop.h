// elder-terms: A terminal application, inspired by personal computing in the 1990s.
// Copyright (c) Kouji Matsui. (@kekyo@mi.kekyo.net)
// Under MIT.
// https://github.com/kekyo/elder-terms/

#pragma once

#include <filesystem>
#include <functional>
#include <memory>
#include <optional>
#include <string>

class wxFrame;
class wxMenuBar;

namespace elder_terms {

struct ControlReply;

/** A desktop-wide shortcut expressible by the active native backend. */
struct WxLauncherHotkey {
  /** wxWidgets modifier mask. */
  int modifiers = 0;
  /** wxWidgets key code. */
  int key = 0;
};

/**
 * Parses one launcher shortcut supported by the desktop backends.
 * @param text A Ctrl, Shift, Alt or Super combination with a letter, digit or F-key.
 * @returns A native shortcut, or no value when disabled or unsupported.
 */
std::optional<WxLauncherHotkey> parse_wx_launcher_hotkey(const std::string &text);

/** Owns the optional desktop tray and global shortcut registrations. */
class WxLauncherDesktop {
public:
  /** Releases all registrations before the launcher window is destroyed. */
  virtual ~WxLauncherDesktop() = default;
  /** Returns whether a registered desktop action can reveal a hidden launcher at startup. */
  virtual bool start_hidden() const = 0;
  /** Returns whether closing the launcher should hide it in the tray. */
  virtual bool hide_on_close() const = 0;
  /** Reloads saved global and connection shortcut settings. */
  virtual void refresh() = 0;
  /** Describes the active global shortcut registration transport and result. */
  virtual std::string hotkey_status_text() const = 0;
};

/**
 * Adds available desktop controls to the launcher's menu bar.
 * @param frame Launcher window that a global action reveals.
 * @param bar Menu bar receiving an optional Desktop menu.
 * @param global_path Complete path to global.ini for the saved shortcut.
 * @param open_profile Starts a saved connection without changing the editor.
 * @returns Owned registrations, destroyed before the window.
 */
std::unique_ptr<WxLauncherDesktop> create_wx_launcher_desktop(
    wxFrame &frame, wxMenuBar &bar, const std::filesystem::path &global_path,
    std::function<void(const std::filesystem::path &)> open_profile);

/** Refreshes the resident launcher's list of open terminal windows. */
void refresh_wx_launcher_desktop_windows();

/** Reports the active shortcut backend or configures a supported compositor fallback. */
ControlReply setup_wx_launcher_hotkeys();

} // namespace elder_terms
