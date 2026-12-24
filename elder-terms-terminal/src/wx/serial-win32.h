// elder-terms: A terminal application, inspired by personal computing in the 1990s.
// Copyright (c) Kouji Matsui. (@kekyo@mi.kekyo.net)
// Under MIT.
// https://github.com/kekyo/elder-terms/

#pragma once

#include "../terminal-transport.h"
#include <elder-terms/settings/serial-settings.h>

namespace elder_terms {

/**
 * Creates a serial connection factory for the Windows terminal.
 * @param settings Validated port name and framing options.
 * @return A factory with cancellable overlapped reads and writes.
 */
TerminalTransportRequest make_win32_serial_request(const SerialConnectionSettings &settings);

}
