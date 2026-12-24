// elder-terms: A terminal application, inspired by personal computing in the 1990s.
// Copyright (c) Kouji Matsui. (@kekyo@mi.kekyo.net)
// Under MIT.
// https://github.com/kekyo/elder-terms/

#pragma once

#include "../terminal-transport.h"
#include <elder-terms/settings/ssh-settings.h>
#include <functional>

namespace elder_terms {

/** Requests the key passphrase for a verified host, throwing on cancellation. */
using SshKeyPrompt = std::function<std::string(const std::string &host)>;

/**
 * Creates a direct SSH connection factory for the Windows terminal.
 * @param settings SSH host, identity file and requested terminal type.
 * @param known_hosts Host-key file, or empty for the user's default.
 * @param prompt Asks the user to unlock an encrypted identity.
 * @return A factory for independent connections to a previously verified host.
 */
TerminalTransportRequest make_win32_ssh_request(const SshConnectionSettings &settings,
                                                 const std::string &known_hosts,
                                                 SshKeyPrompt prompt);

}
