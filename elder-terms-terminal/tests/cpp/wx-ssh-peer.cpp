// elder-terms: A terminal application, inspired by personal computing in the 1990s.
// Copyright (c) Kouji Matsui. (@kekyo@mi.kekyo.net)
// Under MIT.
// https://github.com/kekyo/elder-terms/

// An isolated, single-client SSH peer. No command execution or file access via SSH.
#include <winsock2.h>
#include <libssh/server.h>
#include <libssh/callbacks.h>
#include <libssh/sftp.h>
#include <cstdio>
#include <string>
#include <string_view>
#include <algorithm>
#include <cstdint>

static ssh_key client_key;
static ssh_channel shell, files, channels[2];
static ssh_channel_callbacks_struct events[2];
static int opened;
static bool accepted, listed, received;
static std::string input;
static const std::string contents(69023, 'x');

static int authenticate(ssh_session, const char *user, ssh_key key, char state, void *) {
  if (std::string_view(user) != "test" || ssh_key_cmp(client_key, key, SSH_KEY_CMP_PUBLIC) != 0)
    return SSH_AUTH_DENIED;
  if (state == SSH_PUBLICKEY_STATE_NONE) return SSH_AUTH_SUCCESS;
  if (state != SSH_PUBLICKEY_STATE_VALID) return SSH_AUTH_DENIED;
  accepted = true;
  return SSH_AUTH_SUCCESS;
}
static int data(ssh_session, ssh_channel, void *source, std::uint32_t size, int, void *) {
  input.append(static_cast<const char *>(source), size);
  return size;
}
static int pty(ssh_session, ssh_channel, const char *, int, int, int, int, void *) { return 0; }
static int start(ssh_session, ssh_channel ch, void *) {
  if (shell) return 1;
  shell = ch;
  return 0;
}
static int subsystem(ssh_session, ssh_channel ch, const char *name, void *) {
  if (files || std::string_view(name) != "sftp") return 1;
  files = ch;
  return 0;
}
static ssh_channel open_channel(ssh_session session, void *) {
  if (!accepted || opened >= 2) return nullptr;
  auto &cb = events[opened];
  auto ch = channels[opened++] = ssh_channel_new(session);
  if (!ch) return nullptr;
  if (!shell) {
    cb.channel_pty_request_function = pty;
    cb.channel_shell_request_function = start;
    cb.channel_data_function = data;
  } else {
    cb.channel_subsystem_request_function = subsystem;
  }
  ssh_callbacks_init(&cb);
  if (ssh_set_channel_callbacks(ch, &cb) != SSH_OK) return nullptr;
  return ch;
}
static void title(std::string text) {
  text = "\033]2;" + text + "\007";
  ssh_channel_write(shell, text.data(), text.size());
}
// This read-only SFTP view contains one synthetic file. Ignore paths from the
// client and never open a real file or dispatch a command from either channel.
static int answer(sftp_client_message msg, ssh_event event) {
  const auto type = sftp_client_message_get_type(msg);

  const auto path = msg->filename ? std::string_view(msg->filename) : std::string_view{};
  sftp_attributes_struct file{}, directory{};
  file.flags = SSH_FILEXFER_ATTR_SIZE | SSH_FILEXFER_ATTR_PERMISSIONS;
  file.permissions = SSH_S_IFREG | 0444;
  file.size = contents.size();
  directory.flags = SSH_FILEXFER_ATTR_PERMISSIONS;
  directory.permissions = SSH_S_IFDIR | 0555;
  switch (type) {
    case SSH_FXP_INIT: {
      // Negotiate SFTP v3 without advertising extensions.
      constexpr unsigned char version[] = {0,0,0,5,SSH_FXP_VERSION,0,0,0,3};
      return ssh_channel_write(files, version, sizeof version) == sizeof version ? 0 : -1;
    }
    case SSH_FXP_REALPATH: return sftp_reply_name(msg, "/", &directory);
    case SSH_FXP_LSTAT:
    case SSH_FXP_STAT: return sftp_reply_attr(msg, path == "/" || path == "." ? &directory : &file);
    case SSH_FXP_FSTAT: return sftp_reply_attr(msg, &file);
    case SSH_FXP_OPENDIR:
    case SSH_FXP_OPEN: {
      listed = false;
      auto handle = ssh_string_from_char(type == SSH_FXP_OPEN ? "file" : "dir");
      if (!handle) return SSH_ERROR;
      auto result = sftp_reply_handle(msg, handle);
      ssh_string_free(handle);
      return result;
    }
    case SSH_FXP_READDIR:
      if (listed) return sftp_reply_status(msg, SSH_FX_EOF, "end");
      listed = true;
      if (sftp_reply_names_add(msg, "転送.bin", "転送.bin", &file) != SSH_OK) return SSH_ERROR;
      return sftp_reply_names(msg);
    case SSH_FXP_READ: {
      if (!received) {
        // Wait for the second keystroke on the original shell. The driver
        // sends it only after moving the terminal to another window.
        title("pending");
        while (input == "x" && ssh_event_dopoll(event, -1) != SSH_ERROR) {}
        if (input != "xy") return -1;
        received = true;
        title("continued");
      }
      if (msg->offset >= contents.size()) return sftp_reply_status(msg, SSH_FX_EOF, "end");
      auto count = std::min<std::size_t>(msg->len, contents.size() - msg->offset);
      return sftp_reply_data(msg, contents.data() + msg->offset, static_cast<int>(count));
    }
    case SSH_FXP_CLOSE: return sftp_reply_status(msg, SSH_FX_OK, "closed");
    default: return sftp_reply_status(msg, SSH_FX_OP_UNSUPPORTED, "unsupported");
  }
}
int main() {
  std::setvbuf(stdout, nullptr, _IONBF, 0);
  if (ssh_init() != SSH_OK || ssh_pki_import_pubkey_file("client.pub", &client_key) != SSH_OK) return 2;
  auto listener = ssh_bind_new();
  unsigned int port = 0;
  if (!listener || ssh_bind_options_set(listener, SSH_BIND_OPTIONS_BINDADDR, "127.0.0.1") != SSH_OK ||
      ssh_bind_options_set(listener, SSH_BIND_OPTIONS_BINDPORT, &port) != SSH_OK ||
      ssh_bind_options_set(listener, SSH_BIND_OPTIONS_HOSTKEY, "host") != SSH_OK ||
      ssh_bind_listen(listener) != SSH_OK) return 3;
  sockaddr_in address{};
  int length = sizeof(address);
  if (getsockname(ssh_bind_get_fd(listener), reinterpret_cast<sockaddr *>(&address), &length) != 0) return 4;
  std::printf("%u\n", static_cast<unsigned>(ntohs(address.sin_port)));
  // Accept exactly one connection, including the SFTP subsystem. A
  // reconnect would lose the shell and cannot complete this test.
  auto session = ssh_new();
  if (!session || ssh_bind_accept(listener, session) != SSH_OK) return 5;
  ssh_bind_free(listener);
  ssh_server_callbacks_struct cb{};
  cb.auth_pubkey_function = authenticate;
  cb.channel_open_request_session_function = open_channel;
  ssh_callbacks_init(&cb);
  if (ssh_set_server_callbacks(session, &cb) != SSH_OK) return 6;
  ssh_set_auth_methods(session, SSH_AUTH_METHOD_PUBLICKEY);
  if (ssh_handle_key_exchange(session) != SSH_OK) return 7;
  auto event = ssh_event_new();
  if (!event || ssh_event_add_session(event, session) != SSH_OK) return 8;
  bool announced = false, answered = false;
  while (!files && ssh_event_dopoll(event, -1) != SSH_ERROR) {
    if (shell && !announced) { announced = true; title("ready"); }
    if (input == "x" && !answered) { answered = true; title("before"); }
  }
  if (!files) return 9;
  auto server = sftp_server_new(session, files);
  if (!server) return 10;
  while (auto msg = sftp_get_client_message(server)) {
    auto status = answer(msg, event);
    sftp_client_message_free(msg);
    if (status != SSH_OK) break;
  }
  sftp_server_free(server);
  ssh_channel_close(files);
  while (ssh_is_connected(session) && ssh_event_dopoll(event, -1) != SSH_ERROR) {}
  ssh_event_remove_session(event, session);
  ssh_event_free(event);
  for (auto channel : channels) if (channel) ssh_channel_free(channel);
  ssh_disconnect(session);
  ssh_free(session);
  ssh_key_free(client_key);
  ssh_finalize();
  return received && input == "xy" ? 0 : 11;
}
