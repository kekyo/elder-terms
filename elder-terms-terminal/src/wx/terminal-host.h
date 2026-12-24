// elder-terms: A terminal application, inspired by personal computing in the 1990s.
// Copyright (c) Kouji Matsui. (@kekyo@mi.kekyo.net)
// Under MIT.
// https://github.com/kekyo/elder-terms/

#pragma once

#include "../terminal-transfer.h"
#include <elder-terms/settings/local-session-settings.h>
#include <filesystem>
#include <functional>
#include <memory>
#include <string>
#include <variant>

class wxWindow;

namespace elder_terms {

/** A remote profile whose transport is resolved by the platform host. */
struct RemoteConnectionProfile {
  /** The requested connection INI file. */
  std::filesystem::path path;
  /** Optional known_hosts file for an isolated SSH test server. */
  std::string known_hosts_file;
  /** Launcher defaults to re-read on each connection or retry. */
  std::filesystem::path global_path = {};
};

/** A local command or a saved connection requiring a transport. */
using TerminalSource = std::variant<LocalShellConnectionSettings, RemoteConnectionProfile>;

/** A live shell with a native display owned by the current UI thread. */
struct TerminalHost {
  /** Opens the shared file browser when this terminal offers a file service. */
  std::function<void()> show_files;
  /** Reserves the raw stream and notifies the caller once on completion. */
  std::function<bool(TerminalTransferRequest)> start_modem;
  /** Requests cancellation without closing the terminal. */
  std::function<void()> cancel_modem;
  /** Explanation to display after a transport error, empty on a normal exit. */
  std::string disconnect_reason;
  virtual ~TerminalHost() = default;
  /** Restores keyboard and IME input to the terminal. */
  virtual void focus() = 0;
  /**
   * Rebinds the native display to the panel's current top-level window.
   * @returns False to request rollback without disconnecting the shell.
   */
  virtual bool moved() = 0;
  /** Stops the shell. Completion is reported through the close callback. */
  virtual void stop() = 0;
  /** Copies the current selection to the system clipboard. */
  virtual void copy() = 0;
  /** Asks the terminal to paste the current system clipboard. */
  virtual void paste() = 0;
};

/**
 * Opens a connection and embeds its terminal in the supplied panel.
 * @param parent Panel which remains alive until the host is released.
 * @param source Local shell settings or the remote connection to open.
 * @param closed Notifies the owner exactly once after the connection closes.
 * The owner must defer disposal until the callback returns.
 * @return The live host or an empty pointer if startup failed.
 */
std::unique_ptr<TerminalHost> create_terminal_host(
    wxWindow &parent, const TerminalSource &source,
    std::function<void()> closed);

}
