// elder-terms: A terminal application, inspired by personal computing in the 1990s.
// Copyright (c) Kouji Matsui. (@kekyo@mi.kekyo.net)
// Under MIT.
// https://github.com/kekyo/elder-terms/

#include "wx-launcher-control.h"
#include "wx-local-launcher.h"
#include "wx-launcher-desktop.h"
#include "control-server.h"
#include "control-socket.h"
#include "../../elder-terms-terminal/src/wx/terminal-dispatcher.h"

#include <array>
#include <cerrno>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <stdexcept>
#include <string>
#include <sys/socket.h>
#include <sys/time.h>
#include <wx/frame.h>
#include <wx/menu.h>
#ifdef __WXGTK__
#include <gtk/gtk.h>
#endif

namespace elder_terms {

static const char *control_command(WxLauncherAction action) {
  switch (action) {
    case WxLauncherAction::show: return "open-application";
    case WxLauncherAction::autostart: return "autostart";
    case WxLauncherAction::settings: return "open-settings";
    case WxLauncherAction::about: return "open-about";
  }
  return "";
}

std::optional<int> forward_wx_launcher_request(WxLauncherAction action) {
  try {
    const auto path = control_socket_path();
    const auto address = control_socket_address(path);
    ControlDescriptor connection;
    connection.value = socket(AF_UNIX, SOCK_STREAM | SOCK_CLOEXEC, 0);
    if (connection.value < 0) throw std::runtime_error(std::strerror(errno));
    const timeval timeout{.tv_sec = 5, .tv_usec = 0};
    if (setsockopt(connection.value, SOL_SOCKET, SO_RCVTIMEO, &timeout, sizeof(timeout)) != 0 ||
        setsockopt(connection.value, SOL_SOCKET, SO_SNDTIMEO, &timeout, sizeof(timeout)) != 0)
      throw std::runtime_error(std::strerror(errno));
    if (connect(connection.value, reinterpret_cast<const sockaddr *>(&address), sizeof(address)) != 0) {
      if (errno == ENOENT || errno == ECONNREFUSED) return std::nullopt;
      throw std::runtime_error(std::strerror(errno));
    }
    if (!control_peer_is_owner(connection.value))
      throw std::runtime_error("The control socket belongs to a different user");
    const char *activation = std::getenv("XDG_ACTIVATION_TOKEN");
    const std::string token = activation ? activation : "";
    const std::string packet = std::string(control_command(action)) + '\0' + '\0' + token;
    if (packet.size() > control_request_limit)
      throw std::runtime_error("The control request is too large");
    std::size_t sent = 0;
    while (sent < packet.size()) {
      const auto count = send(connection.value, packet.data() + sent, packet.size() - sent, MSG_NOSIGNAL);
      if (count < 0 && errno == EINTR) continue;
      if (count <= 0) throw std::runtime_error(std::strerror(errno));
      sent += static_cast<std::size_t>(count);
    }
    if (shutdown(connection.value, SHUT_WR) != 0)
      throw std::runtime_error(std::strerror(errno));
    std::string reply;
    std::array<char, 1024> buffer{};
    while (true) {
      const auto count = recv(connection.value, buffer.data(), buffer.size(), 0);
      if (count == 0) break;
      if (count < 0 && errno == EINTR) continue;
      if (count < 0) throw std::runtime_error(std::strerror(errno));
      reply.append(buffer.data(), static_cast<std::size_t>(count));
      if (reply.size() > control_request_limit)
        throw std::runtime_error("Invalid control response");
    }
    if (reply == "OK\n" || (reply.starts_with("OK ") && reply.ends_with('\n'))) return 0;
    std::fprintf(stderr, "Launcher request failed: %s", reply.c_str());
    return 1;
  } catch (const std::runtime_error &error) {
    if (std::string(error.what()).starts_with("XDG_RUNTIME_DIR")) return std::nullopt;
    std::fprintf(stderr, "Launcher request failed: %s\n", error.what());
    return 1;
  }
}

class ResidentLauncherControl final : public WxLauncherControl {
  std::shared_ptr<TerminalDispatcher> loop = terminal_dispatcher();
  ControlServerState *server = nullptr;

public:
  explicit ResidentLauncherControl(wxFrame &launcher) {
    server = create_control_server([&launcher](ControlRequest request, cardio::cancellation cancellation)
        -> cardio::promise<ControlReply> {
      cancellation.throw_if_cancellation_requested();
      if (launcher.IsBeingDeleted()) co_return {false, false, "The launcher is shutting down"};
      switch (request.command) {
        case ControlCommand::open_application:
          if (launcher.IsIconized()) launcher.Iconize(false);
#ifdef __WXGTK__
          gtk_window_present(GTK_WINDOW(launcher.GetHandle()));
#else
          launcher.Show();
          launcher.Raise();
          launcher.SetFocus();
#endif
          co_return {true, false, ""};
        case ControlCommand::open_connection:
        case ControlCommand::open_connection_id: {
          const bool opened = request.connection && open_wx_launcher_saved_connection(launcher,
              *request.connection, request.command == ControlCommand::open_connection_id);
          co_return {opened, false, opened ? "" : "Unknown saved connection"};
        }
        case ControlCommand::open_settings:
        case ControlCommand::open_about:
          wxQueueEvent(&launcher, new wxCommandEvent(wxEVT_MENU,
              request.command == ControlCommand::open_settings ? wxID_PREFERENCES : wxID_ABOUT));
          co_return {true, false, ""};
        case ControlCommand::setup:
          co_return setup_wx_launcher_hotkeys();
        case ControlCommand::autostart:
          co_return {true, false, ""};
      }
      co_return {false, false, "Unknown command"};
    });
  }

  ~ResidentLauncherControl() override { destroy_control_server(server); }
};

std::unique_ptr<WxLauncherControl> create_wx_launcher_control(
    wxFrame &launcher, const std::filesystem::path &root) {
  (void)root;
  if (!std::getenv("XDG_RUNTIME_DIR")) return {};
  auto resident = std::make_unique<ResidentLauncherControl>(launcher);
  wx_launcher_control_started(launcher);
  return resident;
}

}
