// elder-terms: A terminal application, inspired by personal computing in the 1990s.
// Copyright (c) Kouji Matsui. (@kekyo@mi.kekyo.net)
// Under MIT.
// https://github.com/kekyo/elder-terms/

#include "ssh-relay-win32.h"

#include <array>
#include <cstdio>
#include <optional>
#include <stdexcept>
#include <utility>

namespace elder_terms {

struct RelaySocket {
  SOCKET handle = INVALID_SOCKET;
  RelaySocket() = default;
  RelaySocket(const RelaySocket &) = delete;
  RelaySocket &operator=(const RelaySocket &) = delete;
  ~RelaySocket() {
    if (handle != INVALID_SOCKET) closesocket(handle);
  }
  void create() {
    handle = WSASocketW(AF_INET, SOCK_STREAM, IPPROTO_TCP, nullptr, 0, WSA_FLAG_OVERLAPPED);
    if (handle == INVALID_SOCKET) throw std::runtime_error("Cannot create SSH relay socket");
  }
};

struct RelayEvent {
  WSAEVENT handle = WSACreateEvent();
  ~RelayEvent() { if (handle != WSA_INVALID_EVENT) WSACloseEvent(handle); }
};

// libssh on Windows takes a SOCKET, not a channel, as SSH_OPTIONS_FD.
// Only accept the other half of this process's own loopback connection.
struct SshRelay {
  RelaySocket application;
  RelaySocket stream;
  TerminalTransport gateway;
  cardio::cancellation_source shutdown_source;
  std::optional<cardio::promise<void>> incoming;
  std::optional<cardio::promise<void>> outgoing;

  cardio::promise<void> pair(cardio::cancellation stop) {
    stop.throw_if_cancellation_requested();
    RelayEvent connected;
    RelaySocket listener;
    listener.create();
    application.create();
    sockaddr_in address{};
    address.sin_family = AF_INET;
    address.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    auto local = reinterpret_cast<sockaddr *>(&address);
    int len = sizeof(address);
    u_long nonblocking = 1;
    if (bind(listener.handle, local, len) || listen(listener.handle, 1) ||
        getsockname(listener.handle, local, &len) ||
        ioctlsocket(listener.handle, FIONBIO, &nonblocking) ||
        connected.handle == WSA_INVALID_EVENT ||
        WSAEventSelect(application.handle, connected.handle, FD_CONNECT))
      throw std::runtime_error("Cannot prepare the local SSH relay");

    if (::connect(application.handle, local, len)) {
      if (WSAGetLastError() != WSAEWOULDBLOCK)
        throw std::runtime_error("Cannot connect the local SSH relay");
      co_await cardio::from_win32_handle(connected.handle, stop);
      WSANETWORKEVENTS events{};
      if (WSAEnumNetworkEvents(application.handle, connected.handle, &events) ||
          !(events.lNetworkEvents & FD_CONNECT) || events.iErrorCode[FD_CONNECT_BIT])
        throw std::runtime_error("Local SSH relay connection failed");
    }
    sockaddr_in peer{};
    len = sizeof(peer);
    stream.handle = accept(listener.handle, reinterpret_cast<sockaddr *>(&peer), &len);
    u_long blocking = 0;
    if (stream.handle == INVALID_SOCKET || getsockname(application.handle, local, &len) ||
        peer.sin_addr.s_addr != address.sin_addr.s_addr || peer.sin_port != address.sin_port ||
        ioctlsocket(stream.handle, FIONBIO, &blocking) ||
        WSAEventSelect(application.handle, nullptr, 0))
      throw std::runtime_error("Cannot verify the local SSH relay pair");
  }

  cardio::promise<void> pump(bool from_gateway) {
    const auto stop = shutdown_source.get_cancellation();
    const auto handle = reinterpret_cast<HANDLE>(stream.handle);
    std::array<unsigned char, 16384> data;
    try {
      for (;;) {
        if (from_gateway) {
          const auto count = co_await gateway.read(data, stop);
          if (!count) break;
          auto bytes = std::as_bytes(std::span(data).first(count));
          while (!bytes.empty()) {
            const auto written = co_await cardio::win32::write(handle, bytes, stop);
            if (!written) throw std::runtime_error("SSH relay write made no progress");
            bytes = bytes.subspan(written);
          }
        } else {
          const auto count = co_await cardio::win32::read(handle,
              std::as_writable_bytes(std::span(data)), stop);
          if (!count) break;
          co_await gateway.write(std::span(data).first(count), stop);
        }
      }
    } catch (const cardio::canceled_exception &) {
      co_return;
    } catch (const std::exception &error) {
      std::fprintf(stderr, "SSH forwarding stopped: %s\n", error.what());
    }
    // Wake the inner SSH reader on EOF or a failed gateway operation.
    shutdown(stream.handle, SD_BOTH);
  }

  cardio::promise<void> close() {
    (void)shutdown_source.cancel();
    if (incoming) co_await *incoming;
    if (outgoing) co_await *outgoing;
    co_await gateway.close();
  }
};

static cardio::promise<void> close_relay(std::shared_ptr<SshRelay> relay,
    std::function<cardio::promise<void>()> close) {
  co_await close();
  co_await relay->close();
}

cardio::promise<TerminalTransport> open_win32_ssh_relay(TerminalTransport channel,
    std::function<cardio::promise<TerminalTransport>(SOCKET)> connect, cardio::cancellation stop) {
  auto relay = std::make_shared<SshRelay>();
  relay->gateway = std::move(channel);
  std::exception_ptr failure;
  TerminalTransport shell;
  try {
    co_await relay->pair(stop);
    relay->incoming.emplace(relay->pump(true));
    relay->outgoing.emplace(relay->pump(false));
    auto connecting = connect(relay->application.handle);
    shell = std::move(co_await connecting);
  } catch (...) {
    failure = std::current_exception();
  }
  if (failure) {
    co_await relay->close();
    std::rethrow_exception(failure);
  }
  shell.close = [relay, close = std::move(shell.close)] {
    return close_relay(relay, close);
  };
  co_return shell;
}

}
