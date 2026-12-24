// elder-terms: A terminal application, inspired by personal computing in the 1990s.
// Copyright (c) Kouji Matsui. (@kekyo@mi.kekyo.net)
// Under MIT.
// https://github.com/kekyo/elder-terms/

#pragma once

#include "../terminal-transport.h"
#include <elder-terms/settings/telnet-settings.h>

namespace elder_terms {

/**
 * Creates a TELNET connection factory for the Windows terminal.
 * @param settings Validated endpoint and terminal name.
 * @return A factory with cancellable Winsock operations and TELNET negotiation.
 */
TerminalTransportRequest make_win32_telnet_request(const TelnetConnectionSettings &settings);

}
