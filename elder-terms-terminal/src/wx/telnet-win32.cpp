// elder-terms: A terminal application, inspired by personal computing in the 1990s.
// Copyright (c) Kouji Matsui. (@kekyo@mi.kekyo.net)
// Under MIT.
// https://github.com/kekyo/elder-terms/

#include "../../../shared/src/connection-runtime/win32-network.h"
#include "telnet-win32.h"
#include "../telnet-channel.h"

#include <stdexcept>
#include <utility>

namespace elder_terms {

struct Win32Socket {
  WinsockRuntime runtime;
  SOCKET socket = INVALID_SOCKET;
  ~Win32Socket() { close(); }

  void close() {
    if (socket != INVALID_SOCKET) closesocket(std::exchange(socket, INVALID_SOCKET));
  }

  cardio::promise<void> connect_to(const std::string &host, unsigned port, cardio::cancellation stop) {
    stop.throw_if_cancellation_requested();
    auto endpoints = std::move(co_await resolve_win32_endpoints(host, port, stop));
    auto event = std::unique_ptr<void, decltype(&WSACloseEvent)>(WSACreateEvent(), WSACloseEvent);
    if (!event) throw std::runtime_error("Cannot create a socket event");
    for (auto *address = endpoints.get(); address; address = address->ai_next) {
      stop.throw_if_cancellation_requested();
      socket = WSASocketW(address->ai_family, SOCK_STREAM, IPPROTO_TCP, nullptr, 0, WSA_FLAG_OVERLAPPED);
      if (socket == INVALID_SOCKET) continue;
      WSAResetEvent(event.get());
      if (WSAEventSelect(socket, event.get(), FD_CONNECT))
        throw std::runtime_error("Cannot register TELNET connection event");
      auto result = ::connect(socket, address->ai_addr, static_cast<int>(address->ai_addrlen));
      if (result && WSAGetLastError() == WSAEWOULDBLOCK) {
        co_await cardio::from_win32_handle(event.get(), stop);
        WSANETWORKEVENTS events{};
        if (!WSAEnumNetworkEvents(socket, event.get(), &events) &&
            (events.lNetworkEvents & FD_CONNECT)) result = events.iErrorCode[FD_CONNECT_BIT];
      }
      if (result) {
        close();
        continue;
      }
      // The stream operations below use separate OVERLAPPED events.
      u_long nonblocking = 0;
      if (WSAEventSelect(socket, nullptr, 0) || ioctlsocket(socket, FIONBIO, &nonblocking))
        throw std::runtime_error("Cannot configure TELNET stream");
      co_return;
    }
    throw std::runtime_error("TELNET connection failed");
  }

  cardio::promise<void> write(std::span<const unsigned char> bytes, cardio::cancellation stop) {
    while (!bytes.empty()) {
      const auto count = co_await cardio::win32::write(
          reinterpret_cast<HANDLE>(socket), std::as_bytes(bytes), stop);
      if (!count) throw std::runtime_error("TELNET connection closed during write");
      bytes = bytes.subspan(count);
    }
  }
};

static cardio::promise<TerminalTransport> open_telnet(TelnetConnectionSettings settings,
    std::size_t rows, std::size_t columns, cardio::cancellation stop) {
  auto socket = std::make_shared<Win32Socket>();
  co_await socket->connect_to(settings.address, static_cast<unsigned>(settings.port), stop);
  TerminalTransport wire;
  wire.read = [socket](std::span<unsigned char> bytes, cardio::cancellation cancel) {
    return cardio::win32::read(reinterpret_cast<HANDLE>(socket->socket),
                               std::as_writable_bytes(bytes), cancel);
  };
  wire.write = [socket](std::span<const unsigned char> bytes, cardio::cancellation cancel) {
    return socket->write(bytes, cancel);
  };
  wire.close = [socket] {
    socket->close();
    return cardio::resolved();
  };
  auto opening = start_telnet_channel(std::move(wire), std::move(settings.terminal_type),
                                       rows, columns, stop);
  co_return std::move(co_await opening);
}

TerminalTransportRequest make_win32_telnet_request(const TelnetConnectionSettings &settings) {
  TerminalTransportRequest request;
  request.open = [settings](std::size_t rows, std::size_t columns, cardio::cancellation stop) {
    return open_telnet(settings, rows, columns, stop);
  };
  return request;
}

}
