// elder-terms: A terminal application, inspired by personal computing in the 1990s.
// Copyright (c) Kouji Matsui. (@kekyo@mi.kekyo.net)
// Under MIT.
// https://github.com/kekyo/elder-terms/

#pragma once

#include <functional>
#include <memory>

class wxWindow;

namespace elder_terms {

struct LocalShellConnectionSettings;

/** A live shell with a native display owned by the current UI thread. */
struct TerminalHost {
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
 * Opens a local shell and embeds its terminal in the supplied panel.
 * @param parent Panel which remains alive until the host is released.
 * @param settings Validated arguments and terminal type for the child process.
 * @param closed Notifies the owner exactly once after the connection closes.
 * The owner must defer disposal until the callback returns.
 * @return The live host or an empty pointer if startup failed.
 */
std::unique_ptr<TerminalHost> create_terminal_host(
    wxWindow &parent, const LocalShellConnectionSettings &settings,
    std::function<void()> closed);

}
