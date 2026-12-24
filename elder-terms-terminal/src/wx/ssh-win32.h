// elder-terms: A terminal application, inspired by personal computing in the 1990s.
// Copyright (c) Kouji Matsui. (@kekyo@mi.kekyo.net)
// Under MIT.
// https://github.com/kekyo/elder-terms/

#pragma once

#include "../terminal-transport.h"

namespace elder_terms {

struct RemoteConnectionProfile;

/**
 * Loads a direct SSH profile for the Win32 terminal.
 * @param profile Connection file and optional test host-key database.
 * @return A factory for independent connections to a previously verified host.
 * @throws std::runtime_error for invalid or unsupported settings.
 */
TerminalTransportRequest make_win32_ssh_request(const RemoteConnectionProfile &profile);

}
