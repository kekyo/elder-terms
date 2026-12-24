// elder-terms: A terminal application, inspired by personal computing in the 1990s.
// Copyright (c) Kouji Matsui. (@kekyo@mi.kekyo.net)
// Under MIT.
// https://github.com/kekyo/elder-terms/

#pragma once

#include "ssh-win32.h"

namespace elder_terms {

struct RemoteConnectionProfile;

/**
 * Loads a network or serial profile for the Win32 terminal.
 * @param profile Connection file and optional test host-key database.
 * @param prompt Requests the key passphrase after server verification.
 * @return A factory for independent connections using the selected protocol.
 * @throws std::runtime_error for invalid or unsupported settings.
 */
TerminalTransportRequest load_win32_transport(const RemoteConnectionProfile &profile, SshKeyPrompt prompt);

}
