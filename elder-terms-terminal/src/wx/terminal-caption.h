// elder-terms: A terminal application, inspired by personal computing in the 1990s.
// Copyright (c) Kouji Matsui. (@kekyo@mi.kekyo.net)
// Under MIT.
// https://github.com/kekyo/elder-terms/

#pragma once

#include <functional>

class wxFrame;

namespace elder_terms {

struct TerminalFrameSettings;

/** Requests a menu from a title bar button after native dispatch. */
enum class TerminalMenu {
  /** Window, clipboard and tab operations. */
  application,
  /** File transfer operations supported by the current transport. */
  transfer
};

/**
 * Defers opening the requested menu to the owning wx frame.
 * @param frame Frame receiving the command.
 * @param menu Group of commands to present.
 */
void request_terminal_menu(wxFrame &frame, TerminalMenu menu);

/** Optional enhancements to the window manager's standard title bar. */
struct TerminalCaption {
  /** Shows the file transfer button only for a capable terminal. */
  std::function<void(bool)> transfer;
  /** Match the title bar height to the compact view. */
  std::function<void(bool)> compact;
  /** Announce a received data burst on the selected terminal. */
  std::function<void()> receive;
  /** Announce the selected terminal's bell without changing the window focus. */
  std::function<void()> bell;
  /** Applies the selected connection’s icon, color and notification preferences. */
  std::function<void(const TerminalFrameSettings &)> apply = {};
};

/**
 * Configures the platform title bar before the first Show().
 * @param frame Top-level window owning the caption and its controls.
 * @returns Notifications valid until the frame is destroyed.
 */
TerminalCaption create_terminal_caption(wxFrame &frame);

/**
 * Installs the same themed title bar on a file window with its own menu.
 * @param frame File window before its first Show().
 * @returns Controls for the lifetime of the frame.
 */
TerminalCaption create_file_caption(wxFrame &frame);

}
