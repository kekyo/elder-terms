// elder-terms: A terminal application, inspired by personal computing in the 1990s.
// Copyright (c) Kouji Matsui. (@kekyo@mi.kekyo.net)
// Under MIT.
// https://github.com/kekyo/elder-terms/

#pragma once

#include <memory>

#include <cardio.h>

#include "../file-transfer/remote-file-client.h"

namespace elder_terms {

class AuthenticatedSshTransport;

/**
 * Opens an SFTP subsystem over an already authenticated SSH transport.
 *
 * @param transport Shared authenticated SSH transport.
 * @param cancellation Operation cancellation signal.
 * @returns Initialized SFTP client.
 */
cardio::promise<std::shared_ptr<RemoteFileClient>>
open_sftp_client_async(
    std::shared_ptr<AuthenticatedSshTransport> transport,
    cardio::cancellation cancellation);

/**
 * Opens an SFTP client whose uploads always create new files exclusively.
 * @param transport Authenticated transport shared with the terminal.
 * @param cancellation Stops opening the subsystem.
 * @returns Client rejecting writes to any existing path.
 */
cardio::promise<std::shared_ptr<RemoteFileClient>>
open_exclusive_sftp_client_async(
    std::shared_ptr<AuthenticatedSshTransport> transport,
    cardio::cancellation cancellation);

} // namespace elder_terms
