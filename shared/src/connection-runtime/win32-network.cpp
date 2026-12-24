// elder-terms: A terminal application, inspired by personal computing in the 1990s.
// Copyright (c) Kouji Matsui. (@kekyo@mi.kekyo.net)
// Under MIT.
// https://github.com/kekyo/elder-terms/

#include "win32-network.h"

#include <stdexcept>
#include <utility>

// MinGW-w64 11 provides the import library but omits these Windows 8
// declarations from ws2tcpip.h.
extern "C" {
WINSOCK_API_LINKAGE INT WSAAPI GetAddrInfoExCancel(LPHANDLE handle);
WINSOCK_API_LINKAGE INT WSAAPI GetAddrInfoExOverlappedResult(LPOVERLAPPED overlapped);
}

namespace elder_terms {

struct SocketEvent {
  WSAEVENT handle = WSACreateEvent();
  SocketEvent() {
    if (handle == WSA_INVALID_EVENT) throw std::runtime_error("Cannot create a socket event");
  }
  SocketEvent(const SocketEvent &) = delete;
  SocketEvent &operator=(const SocketEvent &) = delete;
  ~SocketEvent() { WSACloseEvent(handle); }
};

WinsockRuntime::WinsockRuntime() {
  WSADATA data{};
  if (WSAStartup(MAKEWORD(2, 2), &data)) throw std::runtime_error("Cannot initialize Winsock");
}

WinsockRuntime::~WinsockRuntime() { WSACleanup(); }

cardio::promise<Win32Endpoints> resolve_win32_endpoints(
    std::string host, unsigned port, cardio::cancellation stop) {
  stop.throw_if_cancellation_requested();
  if (host.empty() || host.find('\0') != std::string::npos)
    throw std::invalid_argument("Invalid network host name");
  const auto size = MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, host.c_str(), -1, nullptr, 0);
  std::wstring name(size, L'\0');
  if (!size || !MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, host.c_str(), -1, name.data(), size))
    throw std::invalid_argument("Invalid UTF-8 in network host name");
  SocketEvent event;
  const auto service = std::to_wstring(port);
  ADDRINFOEXW hints{};
  hints.ai_socktype = SOCK_STREAM;
  hints.ai_protocol = IPPROTO_TCP;
  ADDRINFOEXW *addresses = nullptr;
  OVERLAPPED lookup{};
  lookup.hEvent = event.handle;
  HANDLE query = nullptr;
  auto error = GetAddrInfoExW(name.c_str(), service.c_str(), NS_DNS, nullptr, &hints,
                             &addresses, nullptr, &lookup, nullptr, &query);
  std::exception_ptr interrupted;
  if (error == WSA_IO_PENDING) {
    try {
      co_await cardio::from_win32_handle(event.handle, stop);
    } catch (...) {
      interrupted = std::current_exception();
      GetAddrInfoExCancel(&query);
    }
    // The resolver borrows both the result pointer and the OVERLAPPED.
    if (interrupted) co_await cardio::from_win32_handle(event.handle);
    error = GetAddrInfoExOverlappedResult(&lookup);
  }
  Win32Endpoints owner(addresses, FreeAddrInfoExW);
  if (interrupted) std::rethrow_exception(interrupted);
  if (error) throw std::runtime_error("TCP name resolution failed: " + std::to_string(error));

  co_return owner;
}

struct SocketWatch {
  SOCKET socket;
  WSAEVENT event = WSACreateEvent();
  ~SocketWatch() {
    if (event == WSA_INVALID_EVENT) return;
    // Release the registration before the caller reuses or closes the socket.
    (void)WSAEventSelect(socket, nullptr, 0);
    WSACloseEvent(event);
  }
};

cardio::promise<int> wait_win32_socket(SOCKET socket, int interest, cardio::cancellation stop) {
  stop.throw_if_cancellation_requested();
  SocketWatch watch{socket};
  long events = FD_CLOSE;
  if (interest & POLLIN) events |= FD_READ;
  if (interest & POLLOUT) events |= FD_CONNECT | FD_WRITE;
  if (watch.event == WSA_INVALID_EVENT || WSAEventSelect(socket, watch.event, events))
    throw std::runtime_error("Cannot monitor network socket");
  // FD_WRITE fires on connect and after a blocked send. A client can ask for
  // another chunk while the socket is still writable. Snapshot readiness
  // once after registering the event, then await changes without a timer.
  if (interest & POLLOUT) {
    fd_set writable;
    FD_ZERO(&writable);
    FD_SET(socket, &writable);
    const timeval immediate{};
    const int count = ::select(0, nullptr, &writable, nullptr, &immediate);
    if (count == SOCKET_ERROR) throw std::runtime_error("Cannot inspect network socket");
    if (count > 0) {
      co_return POLLOUT;
    }
  }
  const auto result = co_await cardio::from_win32_handle(watch.event, stop);
  WSANETWORKEVENTS ready{};
  if (result != cardio::win32_handle_event::signaled ||
      WSAEnumNetworkEvents(socket, watch.event, &ready))
    throw std::runtime_error("network socket wait failed");
  int selected = 0;
  if (ready.lNetworkEvents & FD_CLOSE) selected |= POLLHUP;
  if (ready.lNetworkEvents & FD_READ) selected |= POLLIN;
  if (ready.lNetworkEvents & (FD_WRITE | FD_CONNECT)) selected |= POLLOUT;
  for (const auto bit : {FD_CONNECT_BIT, FD_WRITE_BIT, FD_READ_BIT, FD_CLOSE_BIT})
    if ((ready.lNetworkEvents & (1L << bit)) && ready.iErrorCode[bit]) selected |= POLLERR;
  co_return selected;
}

}
