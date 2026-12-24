// elder-terms: A terminal application, inspired by personal computing in the 1990s.
// Copyright (c) Kouji Matsui. (@kekyo@mi.kekyo.net)
// Under MIT.
// https://github.com/kekyo/elder-terms/

#pragma once

#include <winsock2.h>
#include <ws2tcpip.h>
#include <cardio.h>
#include <memory>
#include <string>

namespace elder_terms {

/** One balanced Winsock lifetime for an asynchronous connection. */
struct WinsockRuntime {
  /** Initializes Winsock 2.2 or throws when it cannot be used. */
  WinsockRuntime();
  WinsockRuntime(const WinsockRuntime &) = delete;
  WinsockRuntime &operator=(const WinsockRuntime &) = delete;
  /** Releases this connection's Winsock reference. */
  ~WinsockRuntime();
};

/** Owned results from the Win32 asynchronous resolver. */
using Win32Endpoints = std::unique_ptr<ADDRINFOEXW, decltype(&FreeAddrInfoExW)>;

/**
 * Resolves a TCP endpoint without blocking the window thread.
 * @param host UTF-8 host name or numeric address.
 * @param port Numeric TCP service.
 * @param stop Cancels lookup and waits for the OS to release its buffers.
 * @returns All eligible addresses in resolver order.
 */
cardio::promise<Win32Endpoints> resolve_win32_endpoints(
    std::string host, unsigned port, cardio::cancellation stop);

/**
 * Observes one change in readiness of a nonblocking socket.
 * @param socket Borrowed socket with no concurrent event watcher.
 * @param interest Combination of Winsock POLLIN and POLLOUT.
 * @param stop Interrupts the wait without closing the socket.
 * @returns Ready Winsock events, including POLLHUP and POLLERR.
 */
cardio::promise<int> wait_win32_socket(SOCKET socket, int interest, cardio::cancellation stop);

}
