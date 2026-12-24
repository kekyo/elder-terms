// elder-terms: A terminal application, inspired by personal computing in the 1990s.
// Copyright (c) Kouji Matsui. (@kekyo@mi.kekyo.net)
// Under MIT.
// https://github.com/kekyo/elder-terms/

#include <winsock2.h>
#include <libssh/libssh.h>

#include "ssh-win32.h"
#include "sftp-win32.h"
#include "ssh-relay-win32.h"
#include "../telnet-channel.h"

#include <algorithm>
#include <stdexcept>
#include <utility>

namespace elder_terms {

class Win32SshChannel {
  ssh_session session = ssh_new();
  ssh_channel channel = nullptr;
  WSAEVENT ready = WSA_INVALID_EVENT;
  SOCKET observed = INVALID_SOCKET;
  bool waiting = false;
  std::vector<std::shared_ptr<cardio::promise_source<void>>> listeners;

  void check(int status, const char *operation) const {
    if (status != SSH_OK)
      throw std::runtime_error(std::string(operation) + ": " + ssh_get_error(session));
  }

  cardio::promise<void> wait(cardio::cancellation stop) {
    stop.throw_if_cancellation_requested();
    const auto socket = ssh_get_fd(session);
    if (socket == INVALID_SOCKET) throw std::runtime_error("SSH socket unavailable");
    if (observed != socket) {
      // Keep one registration for the whole connection. Registering FD_WRITE
      // on every read would repeatedly wake a session with no incoming data.
      if (WSAEventSelect(socket, ready, FD_CONNECT | FD_READ | FD_WRITE | FD_CLOSE))
        throw std::runtime_error("Cannot register SSH socket activity");
      observed = socket;
    }
    // libssh may buffer data for either channel while processing one socket
    // event. Recheck every pending channel before waiting for more packets.
    if (waiting) {
      auto signal = std::make_shared<cardio::promise_source<void>>();
      auto pending = signal->get_promise();
      auto registration = stop.on_cancellation_requested([signal] { signal->try_resolve(); });
      listeners.emplace_back(signal);
      co_await pending;
      std::erase(listeners, signal);
      stop.throw_if_cancellation_requested();
      co_return;
    }
    waiting = true;
    std::exception_ptr failure;
    bool signaled = false;
    try {
      signaled = co_await cardio::from_win32_handle(ready, stop) == cardio::win32_handle_event::signaled;
    } catch (...) {
      failure = std::current_exception();
    }
    waiting = false;
    for (const auto &listener : std::exchange(listeners, {})) listener->try_resolve();
    if (failure) std::rethrow_exception(failure);
    WSANETWORKEVENTS events{};
    if (!signaled || WSAEnumNetworkEvents(socket, ready, &events) == SOCKET_ERROR)
      throw std::runtime_error("SSH socket wait failed");
    stop.throw_if_cancellation_requested();
  }

  cardio::promise<void> resize(std::size_t rows, std::size_t columns, cardio::cancellation stop) {
    stop.throw_if_cancellation_requested();
    int status;
    while ((status = ssh_channel_change_pty_size(channel, columns, rows)) == SSH_AGAIN)
      co_await wait(stop);
    check(status, "SSH window resize");
  }

  cardio::promise<std::size_t> read(ssh_channel source, std::span<unsigned char> buffer,
                                    cardio::cancellation stop) {
    for (;;) {
      stop.throw_if_cancellation_requested();
      for (int stream = 0; stream <= (source == channel ? 1 : 0); ++stream) {
        const int count = ssh_channel_read_nonblocking(source, buffer.data(),
            static_cast<uint32_t>(buffer.size()), stream);
        if (count > 0) co_return static_cast<std::size_t>(count);
        if (count == SSH_ERROR) check(count, "SSH read");
      }
      if (ssh_channel_is_eof(source) || ssh_channel_is_closed(source)) co_return 0;
      co_await wait(stop);
    }
  }

  cardio::promise<void> write(ssh_channel destination, std::span<const unsigned char> buffer,
                              cardio::cancellation stop) {
    while (!buffer.empty()) {
      stop.throw_if_cancellation_requested();
      const auto count = ssh_channel_write(destination, buffer.data(),
          static_cast<uint32_t>(std::min<std::size_t>(buffer.size(), 16384)));
      if (count == SSH_AGAIN || count == 0) co_await wait(stop);
      else if (count < 0) check(count, "SSH write");
      else buffer = buffer.subspan(static_cast<std::size_t>(count));
    }
  }

  static cardio::promise<std::shared_ptr<RemoteFileClient>> open_sftp(
      std::shared_ptr<Win32SshChannel> owner, cardio::cancellation stop) {
    stop.throw_if_cancellation_requested();
    auto files = std::shared_ptr<ssh_channel_struct>(ssh_channel_new(owner->session), ssh_channel_free);
    if (!files) throw std::runtime_error("Cannot allocate SFTP channel");
    int result;
    while ((result = ssh_channel_open_session(files.get())) == SSH_AGAIN) co_await owner->wait(stop);
    owner->check(result, "Open SFTP channel");
    while ((result = ssh_channel_request_subsystem(files.get(), "sftp")) == SSH_AGAIN)
      co_await owner->wait(stop);
    owner->check(result, "Start SFTP subsystem");
    TerminalTransport transport;
    transport.read = [owner, files](std::span<unsigned char> buffer, cardio::cancellation cancel) {
      return owner->read(files.get(), buffer, cancel);
    };
    transport.write = [owner, files](std::span<const unsigned char> buffer, cardio::cancellation cancel) {
      return owner->write(files.get(), buffer, cancel);
    };
    auto starting = open_win32_sftp(std::move(transport), stop);
    co_return co_await starting;
  }

  void close() {
    if (channel) ssh_channel_free(std::exchange(channel, nullptr));
    if (session) {
      ssh_disconnect(session);
      ssh_free(std::exchange(session, nullptr));
    }
    if (ready != WSA_INVALID_EVENT)
      WSACloseEvent(std::exchange(ready, WSA_INVALID_EVENT));
  }

public:
  ~Win32SshChannel() { close(); }

  static cardio::promise<std::shared_ptr<Win32SshChannel>> authenticate(SshEndpointSettings endpoint,
      std::string known_hosts, SshCredentialPrompt prompt, cardio::cancellation stop,
      SOCKET connection = INVALID_SOCKET) {
    stop.throw_if_cancellation_requested();
    auto owner = std::make_shared<Win32SshChannel>();
    auto session = owner->session;
    if (!session) throw std::runtime_error("Cannot initialize SSH");
    owner->ready = WSACreateEvent();
    if (owner->ready == WSA_INVALID_EVENT) throw std::runtime_error("Cannot create SSH event");

    const unsigned int port = static_cast<unsigned int>(endpoint.port);
    const bool parse_config = false;
    owner->check(ssh_options_set(session, SSH_OPTIONS_PROCESS_CONFIG, &parse_config), "SSH config");
    owner->check(ssh_options_set(session, SSH_OPTIONS_HOST, endpoint.address.c_str()), "SSH host");
    owner->check(ssh_options_set(session, SSH_OPTIONS_PORT, &port), "SSH port");
    if (!endpoint.username.empty())
      owner->check(ssh_options_set(session, SSH_OPTIONS_USER, endpoint.username.c_str()), "SSH user");
    if (!known_hosts.empty())
      owner->check(ssh_options_set(session, SSH_OPTIONS_KNOWNHOSTS, known_hosts.c_str()), "SSH known hosts");
    if (connection != INVALID_SOCKET)
      owner->check(ssh_options_set(session, SSH_OPTIONS_FD, &connection), "SSH relay socket");
    ssh_set_blocking(session, 0);
    int result;
    while ((result = ssh_connect(session)) == SSH_AGAIN) co_await owner->wait(stop);
    owner->check(result, "SSH connect");
    if (ssh_session_is_known_server(session) != SSH_KNOWN_HOSTS_OK)
      throw std::runtime_error("SSH host key is unknown or has changed. Verify known_hosts before connecting.");

    if (endpoint.identity_file.empty()) {
      struct Password {
        std::string value;
        ~Password() { SecureZeroMemory(value.data(), value.size()); }
      };
      const Password password{prompt(SshSecret::password, endpoint.address)};
      stop.throw_if_cancellation_requested();
      while ((result = ssh_userauth_password(session, nullptr, password.value.c_str())) == SSH_AUTH_AGAIN)
        co_await owner->wait(stop);
      if (result != SSH_AUTH_SUCCESS) throw std::runtime_error("SSH password authentication failed");
    } else {
      ssh_key key = nullptr;
      auto status = ssh_pki_import_privkey_file(endpoint.identity_file.c_str(), "", nullptr, nullptr, &key);
      if (status == SSH_ERROR) {
        auto secret = prompt(SshSecret::passphrase, endpoint.address);
        status = ssh_pki_import_privkey_file(endpoint.identity_file.c_str(), secret.c_str(),
                                              nullptr, nullptr, &key);
        SecureZeroMemory(secret.data(), secret.size());
      }
      if (status != SSH_OK) throw std::runtime_error("Cannot load the SSH private key");
      const std::unique_ptr<ssh_key_struct, decltype(&ssh_key_free)> identity(key, ssh_key_free);
      stop.throw_if_cancellation_requested();
      while ((result = ssh_userauth_publickey(session, nullptr, key)) == SSH_AUTH_AGAIN)
        co_await owner->wait(stop);
      if (result != SSH_AUTH_SUCCESS) throw std::runtime_error("SSH public key authentication failed");
    }

    auto channel = owner->channel = ssh_channel_new(session);
    if (!channel) throw std::runtime_error("Cannot create SSH channel");
    co_return owner;
  }

  static cardio::promise<TerminalTransport> open(SshConnectionSettings settings,
      std::string known_hosts, SshCredentialPrompt prompt, std::size_t rows, std::size_t columns,
      cardio::cancellation stop, SOCKET connection = INVALID_SOCKET) {
    auto owner = co_await authenticate(settings.endpoint, known_hosts, prompt, stop, connection);
    auto channel = owner->channel;
    int result;
    while ((result = ssh_channel_open_session(channel)) == SSH_AGAIN) co_await owner->wait(stop);
    owner->check(result, "SSH open channel");
    while ((result = ssh_channel_request_pty_size(channel, settings.terminal_type.c_str(),
               columns, rows)) == SSH_AGAIN) co_await owner->wait(stop);
    owner->check(result, "SSH request terminal");
    while ((result = ssh_channel_request_shell(channel)) == SSH_AGAIN) co_await owner->wait(stop);
    owner->check(result, "SSH request shell");
    auto transport = stream(owner);
    transport.open_files = [owner](cardio::cancellation cancel) { return open_sftp(owner, cancel); };
    transport.resize = [owner](std::size_t height, std::size_t width, cardio::cancellation cancellation) {
      return owner->resize(height, width, cancellation);
    };
    co_return transport;
  }

  static cardio::promise<TerminalTransport> forward(SshEndpointSettings gateway,
      std::string known_hosts, SshCredentialPrompt prompt, std::string host, int port, cardio::cancellation stop) {
    auto owner = co_await authenticate(gateway, known_hosts, prompt, stop);
    int result;
    while ((result = ssh_channel_open_forward(owner->channel, host.c_str(), port,
                                               "127.0.0.1", 0)) == SSH_AGAIN)
      co_await owner->wait(stop);
    owner->check(result, "SSH forward");
    co_return stream(owner);
  }

  static TerminalTransport stream(const std::shared_ptr<Win32SshChannel> &owner) {
    TerminalTransport transport;
    transport.read = [owner](std::span<unsigned char> bytes, cardio::cancellation cancellation) {
      return owner->read(owner->channel, bytes, cancellation);
    };
    transport.write = [owner](std::span<const unsigned char> bytes, cardio::cancellation cancellation) {
      return owner->write(owner->channel, bytes, cancellation);
    };
    transport.close = [owner]() {
      owner->close();
      return cardio::resolved();
    };
    return transport;
  }
};

static cardio::promise<TerminalTransport> open_forwarded_ssh(SshConnectionSettings settings,
    SshEndpointSettings gateway, std::string hosts, SshCredentialPrompt prompt,
    std::size_t rows, std::size_t columns, cardio::cancellation stop) {
  auto forwarding = Win32SshChannel::forward(gateway, hosts, prompt, settings.endpoint.address,
                                              static_cast<int>(settings.endpoint.port), stop);
  auto channel = std::move(co_await forwarding);
  auto shell = open_win32_ssh_relay(std::move(channel),
      [settings, hosts, prompt, rows, columns, stop](SOCKET connection) {
        return Win32SshChannel::open(settings, hosts, prompt, rows, columns, stop, connection);
      }, stop);
  co_return std::move(co_await shell);
}

TerminalTransportRequest make_win32_ssh_request(const SshConnectionSettings &settings,
                                                 const SshProxySettings &gateway,
                                                 const std::string &known_hosts,
                                                 SshCredentialPrompt prompt) {
  TerminalTransportRequest request;
  request.open = [settings, gateway, hosts = known_hosts, prompt = std::move(prompt)](
      std::size_t rows, std::size_t columns, cardio::cancellation stop) {
    if (gateway.enabled)
      return open_forwarded_ssh(settings, gateway.endpoint, hosts, prompt, rows, columns, stop);
    return Win32SshChannel::open(settings, hosts, prompt, rows, columns, stop);
  };
  return request;
}

static cardio::promise<TerminalTransport> open_forwarded_telnet(TelnetConnectionSettings settings,
    SshEndpointSettings gateway, std::string hosts, SshCredentialPrompt prompt,
    std::size_t rows, std::size_t columns, cardio::cancellation stop) {
  auto forwarding = Win32SshChannel::forward(gateway, hosts, prompt, settings.address,
                                              static_cast<int>(settings.port), stop);
  auto telnet = start_telnet_channel(std::move(co_await forwarding), settings.terminal_type,
                                     rows, columns, stop);
  co_return std::move(co_await telnet);
}

TerminalTransportRequest make_win32_forwarded_telnet(const TelnetConnectionSettings &settings,
    const SshEndpointSettings &gateway, const std::string &known_hosts, SshCredentialPrompt prompt) {
  TerminalTransportRequest request;
  request.open = [settings, gateway, hosts = known_hosts, prompt = std::move(prompt)](
      std::size_t rows, std::size_t columns, cardio::cancellation stop) {
    return open_forwarded_telnet(settings, gateway, hosts, prompt, rows, columns, stop);
  };
  return request;
}

}
