// elder-terms: A terminal application, inspired by personal computing in the 1990s.
// Copyright (c) Kouji Matsui. (@kekyo@mi.kekyo.net)
// Under MIT.
// https://github.com/kekyo/elder-terms/

#pragma once

#include <filesystem>
#include <memory>
#include <optional>

class wxFrame;

namespace elder_terms {

/** Command-line request sent to a resident launcher. */
enum class WxLauncherAction {
  /** Reveal the launcher. */
  show,
  /** Ignore a repeated desktop-session autostart request. */
  autostart,
  /** Open the application settings. */
  settings,
  /** Open application information. */
  about,
};

/**
 * Forwards one startup request to a launcher in this user's runtime session.
 * @param action Requested startup action.
 * @return No value when no launcher owns the socket; otherwise the process exit status.
 */
std::optional<int> forward_wx_launcher_request(WxLauncherAction action);

/** Owns the private control socket and its event dispatcher. */
class WxLauncherControl {
public:
  /** Releases the control socket before its launcher frame is destroyed. */
  virtual ~WxLauncherControl() = default;
};

/**
 * Starts control of the visible profile launcher on the GUI thread.
 * @param launcher Existing launcher frame.
 * @param root Configuration root containing connections/.
 * @return Owned server, or empty when the runtime directory is unavailable.
 * @throws std::runtime_error when another process owns the socket or binding fails.
 */
std::unique_ptr<WxLauncherControl> create_wx_launcher_control(
    wxFrame &launcher, const std::filesystem::path &root);

}
