// elder-terms: A terminal application, inspired by personal computing in the 1990s.
// Copyright (c) Kouji Matsui. (@kekyo@mi.kekyo.net)
// Under MIT.
// https://github.com/kekyo/elder-terms/

#include <winsock2.h>
#include <libssh/libssh.h>

#include "ssh-win32.h"
#include "terminal-host.h"
#include <elder-terms/settings/ssh-settings.h>

#include <algorithm>
#include <stdexcept>
#include <utility>

namespace elder_terms {

class Win32SshChannel {
  ssh_session session = ssh_new();
  ssh_channel channel = nullptr;
  WSAEVENT ready = WSA_INVALID_EVENT;
  SOCKET observed = INVALID_SOCKET;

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
    const auto event = co_await cardio::from_win32_handle(ready, stop);
    stop.throw_if_cancellation_requested();
    WSANETWORKEVENTS events{};
    if (event != cardio::win32_handle_event::signaled ||
        WSAEnumNetworkEvents(socket, ready, &events) == SOCKET_ERROR)
      throw std::runtime_error("SSH socket wait failed");
  }

  cardio::promise<void> resize(std::size_t rows, std::size_t columns, cardio::cancellation stop) {
    stop.throw_if_cancellation_requested();
    int status;
    while ((status = ssh_channel_change_pty_size(channel, columns, rows)) == SSH_AGAIN)
      co_await wait(stop);
    check(status, "SSH window resize");
  }

  cardio::promise<std::size_t> read(std::span<unsigned char> buffer, cardio::cancellation stop) {
    for (;;) {
      stop.throw_if_cancellation_requested();
      for (const int stream : {0, 1}) {
        const int count = ssh_channel_read_nonblocking(channel, buffer.data(),
            static_cast<uint32_t>(buffer.size()), stream);
        if (count > 0) co_return static_cast<std::size_t>(count);
        if (count == SSH_ERROR) check(count, "SSH read");
      }
      if (ssh_channel_is_eof(channel) || ssh_channel_is_closed(channel)) co_return 0;
      co_await wait(stop);
    }
  }

  cardio::promise<void> write(std::span<const unsigned char> buffer, cardio::cancellation stop) {
    while (!buffer.empty()) {
      stop.throw_if_cancellation_requested();
      const auto count = ssh_channel_write(channel, buffer.data(),
          static_cast<uint32_t>(std::min<std::size_t>(buffer.size(), 16384)));
      if (count == SSH_AGAIN || count == 0) co_await wait(stop);
      else if (count < 0) check(count, "SSH write");
      else buffer = buffer.subspan(static_cast<std::size_t>(count));
    }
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

  static cardio::promise<TerminalTransport> open(SshConnectionSettings settings,
      std::string known_hosts, std::size_t rows, std::size_t columns, cardio::cancellation stop) {
    stop.throw_if_cancellation_requested();
    auto owner = std::make_shared<Win32SshChannel>();
    auto session = owner->session;
    if (!session) throw std::runtime_error("Cannot initialize SSH");
    owner->ready = WSACreateEvent();
    if (owner->ready == WSA_INVALID_EVENT) throw std::runtime_error("Cannot create SSH event");

    const auto &endpoint = settings.endpoint;
    const unsigned int port = static_cast<unsigned int>(endpoint.port);
    const bool parse_config = false;
    owner->check(ssh_options_set(session, SSH_OPTIONS_PROCESS_CONFIG, &parse_config), "SSH config");
    owner->check(ssh_options_set(session, SSH_OPTIONS_HOST, endpoint.address.c_str()), "SSH host");
    owner->check(ssh_options_set(session, SSH_OPTIONS_PORT, &port), "SSH port");
    if (!endpoint.username.empty())
      owner->check(ssh_options_set(session, SSH_OPTIONS_USER, endpoint.username.c_str()), "SSH user");
    if (!known_hosts.empty())
      owner->check(ssh_options_set(session, SSH_OPTIONS_KNOWNHOSTS, known_hosts.c_str()), "SSH known hosts");
    ssh_set_blocking(session, 0);
    int result;
    while ((result = ssh_connect(session)) == SSH_AGAIN) co_await owner->wait(stop);
    owner->check(result, "SSH connect");
    if (ssh_session_is_known_server(session) != SSH_KNOWN_HOSTS_OK)
      throw std::runtime_error("SSH host key is unknown or has changed. Verify known_hosts before connecting.");

    {
      ssh_key key = nullptr;
      if (ssh_pki_import_privkey_file(endpoint.identity_file.c_str(), "", nullptr, nullptr, &key) != SSH_OK)
        throw std::runtime_error("Cannot load the SSH private key. Passphrase input is not yet available.");
      const std::unique_ptr<ssh_key_struct, decltype(&ssh_key_free)> identity(key, ssh_key_free);
      while ((result = ssh_userauth_publickey(session, nullptr, key)) == SSH_AUTH_AGAIN)
        co_await owner->wait(stop);
      if (result != SSH_AUTH_SUCCESS) throw std::runtime_error("SSH public key authentication failed");
    }

    auto channel = owner->channel = ssh_channel_new(session);
    if (!channel) throw std::runtime_error("Cannot create SSH channel");
    while ((result = ssh_channel_open_session(channel)) == SSH_AGAIN) co_await owner->wait(stop);
    owner->check(result, "SSH open channel");
    while ((result = ssh_channel_request_pty_size(channel, settings.terminal_type.c_str(),
               columns, rows)) == SSH_AGAIN) co_await owner->wait(stop);
    owner->check(result, "SSH request terminal");
    while ((result = ssh_channel_request_shell(channel)) == SSH_AGAIN) co_await owner->wait(stop);
    owner->check(result, "SSH request shell");
    TerminalTransport transport;
    transport.read = [owner](std::span<unsigned char> bytes, cardio::cancellation cancellation) {
      return owner->read(bytes, cancellation);
    };
    transport.write = [owner](std::span<const unsigned char> bytes, cardio::cancellation cancellation) {
      return owner->write(bytes, cancellation);
    };
    transport.resize = [owner](std::size_t height, std::size_t width, cardio::cancellation cancellation) {
      return owner->resize(height, width, cancellation);
    };
    transport.close = [owner]() {
      owner->close();
      return cardio::resolved();
    };
    co_return transport;
  }
};

TerminalTransportRequest make_win32_ssh_request(const RemoteConnectionProfile &profile) {
  const auto path = profile.path.u8string();
  const auto name = std::string(path.begin(), path.end());
  std::unique_ptr<GKeyFile, decltype(&g_key_file_unref)> file(g_key_file_new(), &g_key_file_unref);
  if (!g_key_file_load_from_file(file.get(), name.c_str(), G_KEY_FILE_NONE, nullptr))
    throw std::runtime_error("Cannot read connection file");
  std::unique_ptr<gchar, decltype(&g_free)> type(
      g_key_file_get_string(file.get(), "general", "type", nullptr), g_free);
  if (!type || std::string(type.get()) != "ssh") throw std::runtime_error("Unsupported connection type");
  if (g_key_file_has_key(file.get(), "ssh_proxy", "enabled", nullptr)) {
    GError *error = nullptr;
    const auto enabled = g_key_file_get_boolean(file.get(), "ssh_proxy", "enabled", &error);
    if (enabled || error) {
      g_clear_error(&error);
      throw std::runtime_error("SSH proxy settings are not supported on Windows");
    }
  }
  auto store = create_settings_store(ssh_connection_setting_definitions());
  std::vector<std::string> warnings;
  load_settings_store_from_key_file(&store, file.get(), &warnings);
  append_ssh_connection_warnings(store, &warnings);
  if (!warnings.empty()) throw std::runtime_error(warnings.front());
  const auto settings = ssh_connection_settings(store);
  if (settings.endpoint.identity_file.empty())
    throw std::runtime_error("A private key file is required for SSH on Windows");
  TerminalTransportRequest request;
  request.open = [settings, hosts = profile.known_hosts_file](
      std::size_t rows, std::size_t columns, cardio::cancellation stop) {
    return Win32SshChannel::open(settings, hosts, rows, columns, stop);
  };
  return request;
}

}
