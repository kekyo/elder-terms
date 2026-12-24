// elder-terms: A terminal application, inspired by personal computing in the 1990s.
// Copyright (c) Kouji Matsui. (@kekyo@mi.kekyo.net)
// Under MIT.
// https://github.com/kekyo/elder-terms/

#pragma once

#include "../terminal-transport.h"

namespace elder_terms {

class RemoteFileClient;

/**
 * Starts SFTP version 3 on an authenticated subsystem stream.
 * @param stream Exclusive byte stream, with lifetime owned by its callbacks.
 * @param stop Cancellation of the initialization exchange.
 * @returns Single-operation, nonblocking remote file client.
 */
cardio::promise<std::shared_ptr<RemoteFileClient>>
open_win32_sftp(TerminalTransport stream, cardio::cancellation stop);

}
