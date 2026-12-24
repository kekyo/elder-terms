// elder-terms: A terminal application, inspired by personal computing in the 1990s.
// Copyright (c) Kouji Matsui. (@kekyo@mi.kekyo.net)
// Under MIT.
// https://github.com/kekyo/elder-terms/

#pragma once

#include "main-window.h"
#include <wx/init.h>
#include <functional>

namespace elder_terms {

/**
 * Moves the builder's content and title bar to a wxGTK frame.
 * @param ui Loaded launcher including its settings editor.
 * @param close Called when the window manager asks to close the frame.
 * @return False if the wxGTK runtime or native child could not be created.
 */
bool attach_wx_launcher(LauncherMainWindow &ui, std::function<void()> close);

/** Shows the frame after measuring the current contents. @param ui Attached launcher. */
void show_wx_launcher(LauncherMainWindow &ui);

/** Hides the launcher without closing its tray session. @param ui Attached launcher. */
void hide_wx_launcher(LauncherMainWindow &ui);

/** Releases the frame before the builder. @param ui Launcher to release. */
void release_wx_launcher(LauncherMainWindow &ui);

}
