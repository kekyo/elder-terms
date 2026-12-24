// elder-terms: A terminal application, inspired by personal computing in the 1990s.
// Copyright (c) Kouji Matsui. (@kekyo@mi.kekyo.net)
// Under MIT.
// https://github.com/kekyo/elder-terms/

#pragma once

#include <winsock2.h>
#include "../terminal-transport.h"

namespace elder_terms {

/**
 * Supplies an SSH forwarding channel as a socket for the second SSH handshake.
 * @param channel Authenticated direct-tcpip stream owned until the inner shell closes.
 * @param connect Starts the destination session on a borrowed connected socket.
 * @param stop Cancels setup, including the destination handshake.
 * @return The inner shell. Closing it stops and joins both relay directions.
 */
cardio::promise<TerminalTransport> open_win32_ssh_relay(TerminalTransport channel,
    std::function<cardio::promise<TerminalTransport>(SOCKET)> connect, cardio::cancellation stop);

}
