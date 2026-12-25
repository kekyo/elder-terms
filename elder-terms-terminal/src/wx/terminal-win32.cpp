// elder-terms: A terminal application, inspired by personal computing in the 1990s.
// Copyright (c) Kouji Matsui. (@kekyo@mi.kekyo.net)
// Under MIT.
// https://github.com/kekyo/elder-terms/

#include "terminal-host.h"
#include "terminal-caption.h"
#include "terminal-dispatcher.h"
#include "terminal-shortcut.h"
#include "remote-win32.h"
#include "modem-session.h"
#include "../../../elder-terms-file-transfer/src/file-transfer/wx-transfer-window.h"

#include <elder-terms/settings/local-session-settings.h>
#include <boxrig/win32.h>
#include <boxrig/win32/session.h>
#include <cardio.h>
#include <wx/window.h>
#include <wx/frame.h>
#include <wx/textdlg.h>
#include <wx/utils.h>

#include <algorithm>
#include <array>
#include <cstdio>
#include <cstdint>
#include <memory>
#include <optional>
#include <utility>

namespace elder_terms {

TerminalCaption create_terminal_caption(wxFrame &frame) {
  TerminalCaption caption;
  caption.bell = [&frame] {
    if (!frame.IsActive()) frame.RequestUserAttention();
  };
  return caption;
}

// ConPTY takes one CreateProcessW command line. Preserve the argument boundaries
// already parsed by SettingsStore, including empty arguments and trailing '\'.
static std::wstring local_command_line(const LocalShellConnectionSettings &settings) {
  if (settings.argv.empty()) return L"cmd.exe";
  std::wstring line;
  for (const auto &text : settings.argv) {
    if (!line.empty()) line.push_back(L' ');
    const auto argument = wxString::FromUTF8(text).ToStdWstring();
    if (!argument.empty() && argument.find_first_of(L" \t\"") == std::wstring::npos) {
      line += argument;
      continue;
    }
    line.push_back(L'"');
    std::size_t slashes = 0;
    for (const auto character : argument) {
      if (character == L'\\') {
        ++slashes;
        continue;
      }
      line.append(character == L'"' ? 2 * slashes + 1 : slashes, L'\\');
      slashes = 0;
      line.push_back(character);
    }
    line.append(2 * slashes, L'\\');
    line.push_back(L'"');
  }
  return line;
}

class Win32TerminalHost final : public TerminalHost {
  wxWindow *parent = nullptr;
  int command_on_release = 0;
  std::function<void()> closed;
  std::shared_ptr<bool> alive = std::make_shared<bool>(true);
  std::shared_ptr<TerminalDispatcher> loop = terminal_dispatcher();
  cardio::cancellation_source cancellation;
  std::optional<cardio::promise<void>> activity_watch;
  std::optional<cardio::promise<void>> process_watch;
  std::optional<TerminalTransport> remote;
  WxTransferWindow *files = nullptr;
  std::optional<cardio::promise<void>> remote_write;
  bool writing = false;
  bool resize_pending = false;
  std::size_t rows = 24;
  std::size_t columns = 80;
  boxrig_terminal *terminal = nullptr;
  boxrig_ui_model *model = nullptr;
  boxrig_win32_pty *pty = nullptr;
  boxrig_win32_pty_session *session = nullptr;
  boxrig_win32_terminal_component *component = nullptr;
  bool stopping = false;
  bool servicing = false;
  bool selecting = false;
  unsigned int watches_pending = 2;

  // The connection's existing read loop owns the only outstanding read.
  // Keep at most its current chunk while the file sink catches up.
  std::span<const std::uint8_t> modem_input;
  std::vector<std::uint8_t> modem_prefetch;
  cardio::primitives::conditional modem_data;
  cardio::primitives::conditional modem_space;
  cardio::cancellation_source modem_cancel;
  std::optional<cardio::promise<void>> modem_task;
  bool transferring = false;

  struct Deadline {
    cardio::cancellation_source timer;
    cardio::cancellation_source signal;

    Deadline(std::uint32_t timeout, cardio::cancellation cancel)
        : timer(cardio::cancellations::timeout(timeout)),
          signal(cardio::cancellations::any(cancel, timer.get_cancellation())) {}
    ~Deadline() {
      signal.cancel();
      timer.cancel();
    }
  };

  cardio::promise<void> send_modem(std::span<const std::uint8_t> bytes,
      std::uint32_t timeout, std::size_t &sent, cardio::cancellation cancel) {
    Deadline deadline(timeout, cancel);
    try {
      co_await remote->write(bytes, deadline.signal.get_cancellation());
      sent = bytes.size();
    } catch (const cardio::canceled_exception &) {
      if (cancel.is_cancellation_requested()) throw xyzm_async_cancelled_error("Transfer canceled");
      throw xyzm_async_timeout_error("Transfer write timed out");
    }
  }

  cardio::promise<void> receive_modem(std::span<std::uint8_t> bytes,
      std::uint32_t timeout, std::size_t &received, cardio::cancellation cancel) {
    cancel.throw_if_cancellation_requested();
    if (modem_input.empty()) {
      if (!timeout) throw xyzm_async_timeout_error("Transfer data not ready");
      Deadline deadline(timeout, cancel);
      try {
        while (modem_input.empty()) co_await modem_data.wait(deadline.signal.get_cancellation());
      } catch (const cardio::canceled_exception &) {
        if (cancel.is_cancellation_requested()) throw xyzm_async_cancelled_error("Transfer canceled");
        throw xyzm_async_timeout_error("Transfer read timed out");
      }
    }
    received = std::min(bytes.size(), modem_input.size());
    std::copy_n(modem_input.begin(), received, bytes.begin());
    modem_input = modem_input.subspan(received);
    if (modem_input.empty()) modem_space.trigger();
  }

  void display_remote(std::span<const std::uint8_t> bytes) {
    if (bytes.empty() || stopping) return;
    std::size_t consumed = 0;
    if (boxrig_terminal_feed(terminal, bytes.data(), bytes.size(), &consumed) != BOXRIG_STATUS_OK ||
        consumed != bytes.size())
      throw std::runtime_error("Cannot display the remote terminal stream");
  }


  cardio::promise<void> transfer(TerminalTransferRequest request) {
    transferring = true;
    auto shutdown = cardio::cancellations::any(cancellation.get_cancellation(), modem_cancel.get_cancellation());
    bool succeeded = false;
    try {
      TerminalTransferTransport stream{
        [this](auto bytes, auto timeout, auto &sent, auto stop) {
          return send_modem(bytes, timeout, sent, stop);
        },
        [this](auto bytes, auto timeout, auto &received, auto stop) {
          return receive_modem(bytes, timeout, received, stop);
        },
        [] { return static_cast<std::uint64_t>(GetTickCount64()); },
        [this](auto bytes) { modem_prefetch.assign(bytes.begin(), bytes.end()); }
      };
      co_await run_modem_session(request, std::move(stream),
                                           shutdown.get_cancellation());
      succeeded = true;
    } catch (const std::exception &error) {
      if (request.status) request.status(error.what());
    }
    shutdown.cancel();
    if (succeeded) {
      try {
        display_remote(modem_prefetch);
        display_remote(modem_input);
      } catch (const std::exception &error) {
        disconnect_reason = error.what();
        stop();
      }
    }
    modem_prefetch.clear();
    modem_input = {};
    transferring = false;
    modem_space.trigger();
    if (!stopping) service();
    if (request.finished) request.finished(succeeded);
  }

  static bool report_failure(const char *stage) {
    std::fprintf(stderr, "elder-terms-terminal: %s failed (Win32 error %lu)\n",
        stage, static_cast<unsigned long>(GetLastError()));
    return false;
  }

  void finish_if_stopped() {
    if (stopping && watches_pending == 0 && closed) {
      auto notify = std::move(closed);
      notify();
    }
  }

  static boxrig_input_key_route route_key(const boxrig_key_event *event, void *context) {
    auto *host = static_cast<Win32TerminalHost *>(context);
    return route_terminal_shortcut(*host->parent, *event, host->command_on_release)
        ? BOXRIG_INPUT_KEY_ROUTE_APPLICATION : BOXRIG_INPUT_KEY_ROUTE_TERMINAL;
  }

  static boxrig_input_mouse_route route_mouse(const boxrig_mouse_event *event,
      const boxrig_ui_hit_test_result *hit, void *context) {
    auto &host = *static_cast<Win32TerminalHost *>(context);
    if (route_terminal_pointer(*host.parent, *event)) return BOXRIG_INPUT_MOUSE_ROUTE_APPLICATION;
    auto *view = boxrig_win32_terminal_component_view(host.component);
    if (event->action == BOXRIG_MOUSE_PRESS) {
      host.selecting = false;
      if (event->button != BOXRIG_MOUSE_BUTTON_LEFT ||
          !hit->inside_grid || !hit->text_position_valid ||
          (boxrig_terminal_mouse_reporting_enabled(host.terminal) &&
           !(event->modifiers & BOXRIG_MODIFIER_SHIFT)))
        return BOXRIG_INPUT_MOUSE_ROUTE_TERMINAL;
      const auto kind = event->click_count >= 3 ? BOXRIG_UI_SELECTION_LINE :
          event->click_count == 2 ? BOXRIG_UI_SELECTION_WORD : BOXRIG_UI_SELECTION_CHARACTER;
      host.selecting = boxrig_ui_view_begin_selection(view, kind, hit) == BOXRIG_UI_OK;
      return BOXRIG_INPUT_MOUSE_ROUTE_APPLICATION;
    }
    if (!host.selecting) return BOXRIG_INPUT_MOUSE_ROUTE_TERMINAL;
    if (event->action == BOXRIG_MOUSE_RELEASE ||
        !(event->pressed_buttons & BOXRIG_MOUSE_BUTTON_MASK_LEFT))
      host.selecting = false;
    // A scroll or resize can invalidate the anchor while dragging.
    if (hit->inside_grid && hit->text_position_valid &&
        boxrig_ui_view_update_selection(view, hit) != BOXRIG_UI_OK)
      host.selecting = false;
    return BOXRIG_INPUT_MOUSE_ROUTE_APPLICATION;
  }

  static void request_frame(void *context) {
    auto *host = static_cast<Win32TerminalHost *>(context);
    auto alive = host->alive;
    host->parent->CallAfter([host, alive] {
      if (*alive && !host->stopping) host->service();
    });
  }

  bool allocate(const wxSize &dpi) {
    if (!component || !parent) return false;
    boxrig_font_rendering_policy policy{};
    if (boxrig_win32_terminal_component_get_font_rendering_policy(component, &policy) !=
        BOXRIG_UI_OK) return false;
    if (dpi.x > 0 && dpi.y > 0 && (policy.dpi_x != dpi.x || policy.dpi_y != dpi.y)) {
      policy.dpi_x = static_cast<float>(dpi.x);
      policy.dpi_y = static_cast<float>(dpi.y);
      if (boxrig_win32_terminal_component_set_font_rendering_policy(component, &policy) !=
          BOXRIG_UI_OK) return false;
    }
    const auto size = parent->GetClientSize();
    if (size.x <= 0 || size.y <= 0) return true;
    boxrig_ui_component_allocation allocation{};
    allocation.width = static_cast<unsigned int>(size.x);
    allocation.height = static_cast<unsigned int>(size.y);
    allocation.window_state = BOXRIG_UI_WINDOW_EMBEDDED;
    boxrig_ui_layout_result layout{};
    return boxrig_win32_terminal_component_allocate(component, &allocation, &layout) == BOXRIG_UI_OK;
  }

  bool service_layout() {
    boxrig_ui_layout_action action{};
    while (boxrig_win32_terminal_component_take_layout_action(component, &action)) {
      if (action.kind == BOXRIG_UI_LAYOUT_ACTION_GRID_RESIZE) {
        rows = action.value.grid_resize.rows;
        columns = action.value.grid_resize.columns;
        if (session) {
          if (boxrig_win32_pty_session_resize(session, rows, columns) != BOXRIG_SESSION_OK)
            return false;
        } else {
          if (boxrig_terminal_resize(terminal, rows, columns) != BOXRIG_STATUS_OK)
            return false;
          resize_pending = true;
        }
        if (boxrig_win32_terminal_component_complete_grid_resize(
                component, action.revision, true) != BOXRIG_UI_OK) return false;
      } else if (action.kind == BOXRIG_UI_LAYOUT_ACTION_CONTENT_SIZE) {
        bool applied = false;
        boxrig_ui_layout_result layout{};
        if (boxrig_win32_terminal_component_complete_size_command(
                component, action.revision, BOXRIG_UI_SIZE_ACCEPTED,
                action.value.content_size.width, action.value.content_size.height,
                &applied, &layout) != BOXRIG_UI_OK) return false;
      }
    }
    return true;
  }

  void service() {
    if (stopping || servicing || !component) return;
    servicing = true;
    bool more = false;
    bool peer_closed = false;
    bool failed = false;
    for (int count = 0; count < 8; ++count) {
      boxrig_session_dispatch_result dispatch{};
      boxrig_ui_component_frame_result frame{};
      if ((session && boxrig_win32_pty_session_dispatch(session, &dispatch) != BOXRIG_SESSION_OK) ||
          boxrig_ui_model_synchronize(model) != BOXRIG_UI_OK ||
          !service_layout() ||
          boxrig_win32_terminal_component_frame(component, &frame) != BOXRIG_UI_OK) {
        report_failure("terminal dispatch, layout or frame");
        failed = true;
        break;
      }
      if (signal && dispatch.transport_bytes_read) signal(TerminalSignal::received);
      if (signal && dispatch.transport_bytes_written) signal(TerminalSignal::sent);
      boxrig_host_item item{};
      while (boxrig_terminal_host_item_peek(terminal, &item)) {
        if (item.type == BOXRIG_HOST_ITEM_TITLE && item.payload) {
          if (title_changed) title_changed(std::string(
              reinterpret_cast<const char *>(item.payload), item.payload_length));
        } else if (item.type == BOXRIG_HOST_ITEM_BELL && signal) signal(TerminalSignal::bell);
        if (boxrig_terminal_host_item_consume(terminal) != BOXRIG_STATUS_OK) {
          report_failure("host item consumption");
          failed = true;
          break;
        }
      }
      if (failed) break;
      peer_closed = dispatch.peer_closed;
      more = frame.additional_dispatch ||
          (session && (boxrig_win32_pty_session_interests(session) &
              BOXRIG_SESSION_INTEREST_DISPATCH) != 0);
      if (peer_closed || !more) break;
    }
    const std::uint8_t *bytes = nullptr;
    if (remote && !failed && !writing && !transferring && !stopping &&
        (resize_pending || boxrig_terminal_output_peek(terminal, &bytes)))
      remote_write.emplace(flush_remote());
    servicing = false;
    if (failed || peer_closed) {
      stop();
    } else if (more) {
      request_frame(this);
    }
  }

  cardio::promise<void> flush_remote() {
    writing = true;
    try {
      const auto cancel = cancellation.get_cancellation();
      while (!stopping) {
        if (std::exchange(resize_pending, false))
          co_await remote->resize(rows, columns, cancel);
        const std::uint8_t *bytes = nullptr;
        const auto count = boxrig_terminal_output_peek(terminal, &bytes);
        if (!count) break;
        // boxrig invalidates the borrowed span on the next UI event.
        const std::vector<unsigned char> copy(bytes, bytes + count);
        if (boxrig_terminal_output_consume(terminal, count) != BOXRIG_STATUS_OK)
          throw std::runtime_error("Cannot consume terminal output");
        co_await remote->write(copy, cancel);
        if (signal) signal(TerminalSignal::sent);
      }
    } catch (const std::exception &error) {
      if (!stopping) {
        disconnect_reason = error.what();
        std::fprintf(stderr, "Remote write failed: %s\n", error.what());
        stop();
      }
    }
    writing = false;
  }

  cardio::promise<void> watch_remote(TerminalTransportRequest request) {
    try {
      const auto cancel = cancellation.get_cancellation();
      auto opening = request.open(rows, columns, cancel);
      remote.emplace(std::move(co_await opening));
      set_connected(true);
      start_modem = [this](TerminalTransferRequest task) {
        if (stopping || transferring || writing) return false;
        modem_cancel = {};
        modem_task.emplace(transfer(std::move(task)));
        return true;
      };
      cancel_modem = [this] { modem_cancel.cancel(); };
      if (remote->open_files) {
        show_files = [this] {
          if (!stopping) show_transfer_window(files, "SFTP", remote->open_files);
        };
      }
      // A modal authentication prompt restores focus to the wx panel.
      // Return keyboard input to the native child before the first read.
      if (!stopping) focus();
      service();
      std::array<unsigned char, 4096> buffer{};
      while (!stopping) {
        const auto count = co_await remote->read(buffer, cancel);
        if (count == 0) break;
        if (signal) signal(TerminalSignal::received);
        if (transferring) {
          modem_input = std::span(buffer).first(count);
          modem_data.trigger();
          // The pending transfer borrows buffer. Do not reuse it until the
          // protocol consumed it or returned the remainder to the display.
          while (!modem_input.empty()) co_await modem_space.wait();
        } else {
          display_remote(std::span(buffer).first(count));
          service();
        }
      }
    } catch (const std::exception &error) {
      if (!stopping) {
        disconnect_reason = error.what();
        std::fprintf(stderr, "Remote connection failed: %s\n", error.what());
      }
    }
    stop();
    if (modem_task) co_await *modem_task;
    if (remote_write) co_await *remote_write;
    co_await stop_transfer_window(files);
    if (remote) co_await remote->close();
    --watches_pending;
    finish_if_stopped();
  }

  cardio::promise<void> watch_activity() {
    try {
      while (!stopping) {
        auto *handle = boxrig_win32_pty_session_activity_handle(session);
        const auto event = co_await cardio::from_win32_handle(handle, cancellation.get_cancellation());
        if (event == cardio::win32_handle_event::signaled && !stopping) service();
      }
    } catch (const cardio::canceled_exception &) {
      // The host owns the wait and cancels it before releasing the session.
    } catch (...) {
      if (!stopping) {
        report_failure("session activity wait");
        stop();
      }
    }
    --watches_pending;
    finish_if_stopped();
  }

  cardio::promise<void> watch_process() {
    try {
      const auto event = co_await cardio::from_win32_handle(
          boxrig_win32_pty_process_handle(pty), cancellation.get_cancellation());
      // ConPTY can keep the output pipe open even after cmd.exe has exited.
      if (event == cardio::win32_handle_event::signaled && !stopping) stop();
    } catch (const cardio::canceled_exception &) {
      // The process handle remains owned by the pseudoconsole.
    } catch (...) {
      if (!stopping) {
        report_failure("process wait");
        stop();
      }
    }
    --watches_pending;
    finish_if_stopped();
  }

  bool start_local(const LocalShellConnectionSettings &settings) {
    const auto session_config = boxrig_session_config_default();
    const auto command = local_command_line(settings);
    // The boxrig spawn API inherits the process environment. Spawn each
    // tab synchronously on the UI thread and restore TERM before returning.
    wxString previous;
    const bool had_term = wxGetEnv("TERM", &previous);
    if (!wxSetEnv("TERM", wxString::FromUTF8(settings.terminal_type)))
      return report_failure("TERM setup");
    const auto result = boxrig_win32_pty_spawn(command.c_str(), 24, 80, &pty);
    if (result != 0) report_failure("ConPTY spawn");
    if (!(had_term ? wxSetEnv("TERM", previous) : wxUnsetEnv("TERM")))
      return report_failure("TERM restoration");
    if (result != 0) return false;
    if (boxrig_win32_pty_session_create(terminal, pty, &session_config, &session) != BOXRIG_SESSION_OK)
      return report_failure("ConPTY session creation");
    return true;
  }

  void clipboard(boxrig_ui_view_action_kind kind) {
    const boxrig_ui_view_action action{kind, BOXRIG_UI_CLIPBOARD_TARGET_CLIPBOARD};
    const auto status = boxrig_win32_terminal_component_apply_view_action(component, &action);
    if (status != BOXRIG_UI_OK && status != BOXRIG_UI_UNAVAILABLE) {
      report_failure("clipboard action");
      stop();
    }
    if (!stopping) focus();
  }

public:
  ~Win32TerminalHost() override {
    *alive = false;
    (void)cancellation.cancel();
    activity_watch.reset();
    process_watch.reset();
    boxrig_win32_terminal_component_destroy(component);
    boxrig_win32_pty_session_destroy(session);
    boxrig_win32_pty_destroy(pty);
    boxrig_ui_model_destroy(model);
    boxrig_terminal_destroy(terminal);
  }

  bool start(wxWindow &window, const TerminalSource &source,
             std::function<void()> on_close) {
    parent = &window;
    closed = std::move(on_close);
    auto terminal_config = boxrig_terminal_config_default();
    terminal_config.rows = 24;
    terminal_config.columns = 80;
    auto component_config = boxrig_win32_terminal_component_config_default();
    if (boxrig_terminal_create(&terminal_config, &terminal) != BOXRIG_STATUS_OK)
      return report_failure("terminal creation");
    if (boxrig_ui_model_create(terminal, &model) != BOXRIG_UI_OK)
      return report_failure("UI model creation");
    std::optional<TerminalTransportRequest> request;
    if (const auto *settings = std::get_if<SettingsStore>(&source)) {
      if (!start_local(local_shell_connection_settings(*settings))) return false;
      set_connected(true);
    } else {
      try {
        request = load_win32_transport(std::get<RemoteConnectionProfile>(source),
            [this](SshSecret secret, const std::string &host) {
              const bool key = secret == SshSecret::passphrase;
              const auto description = key ? _("Enter the passphrase for the private key used with ")
                                           : _("Enter the SSH password for ");
              wxPasswordEntryDialog dialog(parent, description + wxString::FromUTF8(host),
                  key ? _("SSH key passphrase") : _("SSH password"));
              if (dialog.ShowModal() != wxID_OK)
                throw std::runtime_error("SSH authentication canceled");
              return dialog.GetValue().utf8_string();
            });
      } catch (const std::exception &error) {
        std::fprintf(stderr, "Cannot load remote connection: %s\n", error.what());
        return false;
      }
    }
    if (boxrig_win32_terminal_component_create_child(GetModuleHandleW(nullptr),
            static_cast<HWND>(parent->GetHandle()), model, &component_config, &component) != BOXRIG_UI_OK)
      return report_failure("terminal child creation");
    if (!allocate(parent->GetDPI())) return report_failure("terminal allocation");
    auto cursor = boxrig_ui_cursor_style_default();
    cursor.shape = BOXRIG_UI_CURSOR_SHAPE_BLOCK;
    cursor.presentation = BOXRIG_UI_CURSOR_PRESENTATION_FOCUSED;
    if (boxrig_ui_view_set_cursor_style(boxrig_win32_terminal_component_view(component), &cursor) != BOXRIG_UI_OK)
      return report_failure("terminal cursor");
    zoom = [this](bool increase) {
      bool changed = false;
      const auto result = boxrig_win32_terminal_component_visual_zoom(component,
          increase ? BOXRIG_FONT_ZOOM_INCREASE : BOXRIG_FONT_ZOOM_DECREASE,
          boxrig_font_visual_step_policy_default(), &changed);
      if (result != BOXRIG_UI_OK) report_failure("terminal zoom");
      else if (changed) request_frame(this);
    };
    if (boxrig_win32_terminal_component_set_visible(component, true) != BOXRIG_UI_OK)
      return report_failure("terminal visibility");
    if (boxrig_win32_terminal_component_set_key_router(component, route_key, this) != BOXRIG_UI_OK)
      return report_failure("terminal key router");
    if (boxrig_win32_terminal_component_set_mouse_router(component, route_mouse, this) != BOXRIG_UI_OK)
      return report_failure("terminal mouse router");
    if (boxrig_win32_terminal_component_set_frame_request_callback(
            component, request_frame, this) != BOXRIG_UI_OK)
      return report_failure("terminal frame callback");
    auto token = alive;
    parent->Bind(wxEVT_SIZE, [this, token](wxSizeEvent &event) {
      if (*token && !stopping && !allocate(parent->GetDPI()))
        report_failure("terminal resize");
      event.Skip();
    });
    parent->Bind(wxEVT_DPI_CHANGED, [this, token](wxDPIChangedEvent &event) {
      if (*token && !stopping) {
        if (!allocate(event.GetNewDPI()) ||
            boxrig_win32_terminal_component_resynchronize_ime_placement(component) ==
                BOXRIG_WIN32_IME_PLACEMENT_ERROR)
          report_failure("terminal DPI change");
        else
          request_frame(this);
      }
      event.Skip();
    });
    // Native text, paste and IME commits can queue terminal output without
    // requesting a repaint. Flush it after wx has dispatched the input batch.
    parent->Bind(wxEVT_IDLE, [this, token](wxIdleEvent &event) {
      const std::uint8_t *bytes = nullptr;
      if (*token && !stopping && boxrig_terminal_output_peek(terminal, &bytes))
        service();
      event.Skip();
    });
    if (request) {
      watches_pending = 1;
      activity_watch.emplace(watch_remote(std::move(*request)));
    } else {
      activity_watch.emplace(watch_activity());
      process_watch.emplace(watch_process());
    }
    service();
    return true;
  }

  void focus() override {
    if (component) (void)boxrig_win32_terminal_component_request_focus(component);
  }

  bool moved() override {
    if (!component || stopping) return false;
    const auto current = boxrig_win32_terminal_component_owned_window(component);
    const auto target = static_cast<HWND>(parent->GetHandle());
    if (GetParent(current) != target &&
        boxrig_win32_terminal_component_reparent(component, target) != BOXRIG_UI_OK) {
      return report_failure("terminal reparent");
    }
    if (!allocate(parent->GetDPI()) ||
        boxrig_win32_terminal_component_resynchronize_ime_placement(component) ==
            BOXRIG_WIN32_IME_PLACEMENT_ERROR) {
      return report_failure("terminal relocation");
    }
    service();
    return !stopping;
  }

  void stop() override {
    if (stopping) return;
    stopping = true;
    (void)cancellation.cancel();
    finish_if_stopped();
  }

  void copy() override { clipboard(BOXRIG_UI_VIEW_ACTION_COPY); }
  void paste() override { clipboard(BOXRIG_UI_VIEW_ACTION_PASTE); }
};

std::unique_ptr<TerminalHost> create_terminal_host(
    wxWindow &parent, const TerminalSource &source,
    std::function<void()> closed, std::span<const std::uint8_t>) {
  auto host = std::make_unique<Win32TerminalHost>();
  if (!host->start(parent, source, std::move(closed))) return {};
  return host;
}

}
