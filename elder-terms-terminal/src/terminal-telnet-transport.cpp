// elder-terms: A terminal application, inspired by personal computing in the 1990s.
// Copyright (c) Kouji Matsui. (@kekyo@mi.kekyo.net)
// Under MIT.
// https://github.com/kekyo/elder-terms/

#include "terminal-transports.h"
#include "terminal-socket-read.h"
#include "../../shared/src/connection-runtime/ssh/ssh-proxy.h"
#include "telnet-channel.h"

#include <cerrno>
#include <memory>
#include <system_error>

namespace elder_terms {

static cardio::promise<void> write_socket(int fd, std::span<const unsigned char> bytes,
    const TerminalSessionCallbacks &callbacks, cardio::cancellation cancellation) {
  std::size_t offset = 0;
  while (offset < bytes.size()) {
    co_await cardio::from_fd(fd, cardio::fd_event::write, cancellation);
    const auto count = ::send(fd, bytes.data() + offset, bytes.size() - offset, MSG_DONTWAIT | MSG_NOSIGNAL);
    if (count > 0) {
      offset += static_cast<std::size_t>(count);
      if (callbacks.activity) callbacks.activity(ActivityIndicatorId::sd);
    }
    else if (count == 0 || (errno != EAGAIN && errno != EWOULDBLOCK && errno != EINTR))
      throw std::system_error(count == 0 ? EPIPE : errno, std::generic_category(), "write TELNET");
  }
}

static cardio::promise<TerminalTransport> open_telnet(TelnetConnectionSettings settings,
    TerminalSessionCallbacks callbacks, AuthenticatedSshTransportOptions options,
    std::size_t rows, std::size_t columns, cardio::cancellation cancellation) {
  if (settings.port <= 0 || settings.port > 65535 || settings.address.empty())
    throw std::system_error(EINVAL, std::generic_category(), "TELNET destination");
  auto route = co_await connect_ssh_proxy_async(options.proxy, settings.address,
      static_cast<std::uint16_t>(settings.port), callbacks, options, cancellation);
  TerminalTransport wire;
  wire.read = [route, callbacks](std::span<unsigned char> bytes, cardio::cancellation stop) -> cardio::promise<std::size_t> {
    const auto count = co_await read_terminal_socket_async(ssh_proxy_connection_fd(route), bytes, stop);
    if (count && callbacks.activity) callbacks.activity(ActivityIndicatorId::rd);
    co_return count;
  };
  wire.write = [route, callbacks](std::span<const unsigned char> bytes, cardio::cancellation stop) {
    return write_socket(ssh_proxy_connection_fd(route), bytes, callbacks, stop);
  };
  wire.close = [route] { return stop_ssh_proxy_connection_async(route); };
  auto result = start_telnet_channel(std::move(wire), std::move(settings.terminal_type),
                                      rows, columns, cancellation);
  co_return std::move(co_await result);
}

TerminalTransportRequest make_telnet_transport_request(TelnetConnectionSettings settings,
    std::string encoding, TerminalSessionCallbacks callbacks, AuthenticatedSshTransportOptions options) {
  TerminalTransportRequest request;
  request.encoding = std::move(encoding);
  request.open = [settings = std::move(settings), callbacks = std::move(callbacks), options = std::move(options)](
      std::size_t rows, std::size_t columns, cardio::cancellation cancellation) {
    return open_telnet(settings, callbacks, options, rows, columns, cancellation);
  };
  return request;
}

}
