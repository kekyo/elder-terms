// elder-terms: A terminal application, inspired by personal computing in the 1990s.
// Copyright (c) Kouji Matsui. (@kekyo@mi.kekyo.net)
// Under MIT.
// https://github.com/kekyo/elder-terms/

#pragma once

#include "remote-file-client.h"

#include <cstdint>
#include <filesystem>
#include <functional>
#include <memory>
#include <optional>
#include <string>

namespace elder_terms {

/**
 * Copies one regular file between the local filesystem and a remote client.
 * @param client Connected remote service; one bulk-transfer slot is acquired.
 * @param upload True to send local_path to remote_path; false to receive it.
 * @param local_path Complete local source or destination path.
 * @param remote_path Complete remote source or destination identity.
 * @param size Expected source size, or nullopt to discover/accept its size.
 * @param progress Receives cumulative bytes after each completed chunk.
 * @param stop Cancels the operation, including its active stream I/O.
 * @remarks The destination must not exist. A partial transfer remains at an
 * exclusively created adjacent temporary path until it is safely committed.
 * Failures and cancellation throw after owned temporary files are cleaned up.
 * A temporary file may remain if the commit result is uncertain.
 */
cardio::promise<void> run_wx_transfer_job(
    std::shared_ptr<RemoteFileClient> client, bool upload,
    std::filesystem::path local_path, std::string remote_path,
    std::optional<std::uint64_t> size,
    std::function<void(std::uint64_t)> progress, cardio::cancellation stop);

}
