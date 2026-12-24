// elder-terms: A terminal application, inspired by personal computing in the 1990s.
// Copyright (c) Kouji Matsui. (@kekyo@mi.kekyo.net)
// Under MIT.
// https://github.com/kekyo/elder-terms/

#pragma once

#include <boxrig/terminal.h>

class wxWindow;

namespace elder_terms {

/**
 * Routes window shortcuts before the native terminal encodes a key.
 * @param parent Panel that owns the current terminal display.
 * @param event Key identity supplied by the platform's boxrig input router.
 * @param command_on_release Tracks a focus-changing command until its key is released.
 * @return True when the application consumes this event.
 */
bool route_terminal_shortcut(wxWindow &parent, const boxrig_key_event &event,
                             int &command_on_release);

/**
 * Routes application pointer gestures before terminal mouse reporting.
 * @param parent The panel containing the terminal.
 * @param event Native pointer input provided by boxrig.
 * @return True when the host consumes the event.
 */
bool route_terminal_pointer(wxWindow &parent, const boxrig_mouse_event &event);

}
