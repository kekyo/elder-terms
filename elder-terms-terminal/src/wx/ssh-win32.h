// elder-terms: A terminal application, inspired by personal computing in the 1990s.
// Copyright (c) Kouji Matsui. (@kekyo@mi.kekyo.net)
// Under MIT.
// https://github.com/kekyo/elder-terms/

#pragma once

#include "../terminal-transport.h"
#include <elder-terms/settings/ssh-proxy-settings.h>
#include <elder-terms/settings/telnet-settings.h>
#include <functional>

namespace elder_terms {

/** Type of secret required by the verified SSH endpoint. */
enum class SshSecret {
  password,    /**< Password sent over the authenticated SSH transport. */
  passphrase,  /**< Passphrase used only to unlock the local identity. */
};

/** Requests a secret for the given host, throwing on cancellation. */
using SshCredentialPrompt = std::function<std::string(SshSecret, const std::string &host)>;

/**
 * Creates an SSH connection factory for the Windows terminal.
 * @param settings SSH host, identity file and requested terminal type.
 * @param gateway Optional SSH gateway and its own login.
 * @param known_hosts Host-key file, or empty for the user's default.
 * @param prompt Requests credentials for the verified host.
 * @return A factory for independent connections to a previously verified host.
 */
TerminalTransportRequest make_win32_ssh_request(const SshConnectionSettings &settings,
                                                 const SshProxySettings &gateway,
                                                 const std::string &known_hosts,
                                                 SshCredentialPrompt prompt);

/**
 * Opens a TELNET connection through a verified SSH server.
 * @param settings Destination, resolved by the SSH server.
 * @param gateway Endpoint of the SSH server.
 * @param known_hosts Host-key file, or empty for the user's default.
 * @param prompt Requests credentials for the verified gateway.
 * @return A factory that never falls back to a direct connection.
 */
TerminalTransportRequest make_win32_forwarded_telnet(const TelnetConnectionSettings &settings,
    const SshEndpointSettings &gateway, const std::string &known_hosts, SshCredentialPrompt prompt);

}
