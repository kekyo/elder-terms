// elder-terms: A terminal application, inspired by personal computing in the 1990s.
// Copyright (c) Kouji Matsui. (@kekyo@mi.kekyo.net)
// Under MIT.
// https://github.com/kekyo/elder-terms/

#pragma once

#include <functional>

class wxFrame;

namespace elder_terms {

/** Optional enhancements to the window manager's standard title bar. */
struct TerminalCaption {
  /** Match the title bar height to the compact view. */
  std::function<void(bool)> compact;
  /** Announce a received data burst on the selected terminal. */
  std::function<void()> receive;
  /** Announce the selected terminal's bell without changing the window focus. */
  std::function<void()> bell;
};

/**
 * Configures the platform title bar before the first Show().
 * @param frame Top-level window owning the caption and its controls.
 * @returns Notifications valid until the frame is destroyed.
 */
TerminalCaption create_terminal_caption(wxFrame &frame);

}
