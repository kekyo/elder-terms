// elder-terms: A terminal application, inspired by personal computing in the 1990s.
// Copyright (c) Kouji Matsui. (@kekyo@mi.kekyo.net)
// Under MIT.
// https://github.com/kekyo/elder-terms/

#pragma once

#include "remote-file-client.h"
#include <functional>

namespace elder_terms {

class AuthenticatedSshTransport;
class WxTransferWindow;
struct WxFileProfile;

/** Opens a file service on the current dispatcher's connection. */
using OpenFileService = std::function<cardio::promise<std::shared_ptr<RemoteFileClient>>(
    cardio::cancellation)>;

/** Initial locations and lifetime of an independent file service. */
struct TransferWindowOptions {
  /** UTF-8 directory in the local filesystem. */
  std::string local_directory;
  /** Address interpreted by the service on first connection. */
  std::string remote_directory;
  /** Stops a client and joins any outstanding service work before release. */
  std::function<cardio::promise<void>(std::shared_ptr<RemoteFileClient>)> stop;
  /** Available only when the active connection provides SSH file hashes. */
  std::function<std::shared_ptr<AuthenticatedSshTransport>()> hash_transport = {};
  /** Editable source and effective preferences, if available. */
  std::shared_ptr<const WxFileProfile> profile = {};
  /** Returns to the launcher. An empty callback keeps the window with its SSH owner. */
  std::function<void()> closed;
};

/**
 * Opens the two-pane transfer window or raises the existing window.
 * @param window Owner's initially null handle. Retain until shutdown.
 * @param service Short protocol label for the window.
 * @param open Factory valid until shutdown completes.
 * @param options Initial directories and service shutdown callbacks.
 */
void show_transfer_window(WxTransferWindow *&window, const std::string &service, OpenFileService open,
                          TransferWindowOptions options = {});

/**
 * Cancels and joins pending work, releases the service, and destroys its window.
 * @param window Owner's handle. Cleared before suspending.
 * @remarks Await completion before disconnecting the underlying terminal.
 */
cardio::promise<void> stop_transfer_window(WxTransferWindow *&window);

}
