// elder-terms: A terminal application, inspired by personal computing in the 1990s.
// Copyright (c) Kouji Matsui. (@kekyo@mi.kekyo.net)
// Under MIT.
// https://github.com/kekyo/elder-terms/

#pragma once

#include "../terminal-transfer-runner.h"

namespace elder_terms {

/**
 * Runs a user-selected modem transfer with exclusive local file creation.
 * @param request Source file or receive directory selected in the wx dialog.
 * @param stream Exclusive binary channel, including the unread-byte callback.
 * @param stop Interrupts the file and protocol operations.
 * @returns Completion after local files and read-ahead have been released.
 */
cardio::promise<void> run_modem_session(TerminalTransferRequest request,
    TerminalTransferTransport stream, cardio::cancellation stop);

}
