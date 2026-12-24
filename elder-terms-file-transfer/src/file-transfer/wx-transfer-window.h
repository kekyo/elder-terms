// elder-terms: A terminal application, inspired by personal computing in the 1990s.
// Copyright (c) Kouji Matsui. (@kekyo@mi.kekyo.net)
// Under MIT.
// https://github.com/kekyo/elder-terms/

#pragma once

#include "remote-file-client.h"
#include <functional>

namespace elder_terms {

class WxTransferWindow;

/** Opens a file service on the current dispatcher's connection. */
using OpenFileService = std::function<cardio::promise<std::shared_ptr<RemoteFileClient>>(
    cardio::cancellation)>;

/**
 * Opens the two-pane transfer window or raises the existing window.
 * @param window Owner's initially null handle. Retain until shutdown.
 * @param service Short protocol label for the window.
 * @param open Factory valid until shutdown completes.
 */
void show_transfer_window(WxTransferWindow *&window, const std::string &service, OpenFileService open);

/**
 * Cancels and joins pending work, releases the service, and destroys its window.
 * @param window Owner's handle. Cleared before suspending.
 * @remarks Await completion before disconnecting the underlying terminal.
 */
cardio::promise<void> stop_transfer_window(WxTransferWindow *&window);

}
