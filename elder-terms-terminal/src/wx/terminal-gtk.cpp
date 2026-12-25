// elder-terms: A terminal application, inspired by personal computing in the 1990s.
// Copyright (c) Kouji Matsui. (@kekyo@mi.kekyo.net)
// Under MIT.
// https://github.com/kekyo/elder-terms/

#include "terminal-host.h"
#include "wx-terminal-dock.h"
#include "terminal-dispatcher.h"
#include "terminal-shortcut.h"
#include "wx-terminal-transfer-dialog.h"
#include "modem-session.h"
#include "../terminal-command.h"
#include "../terminal-log.h"
#include "../terminal-renderer-status.h"
#include "../terminal-view-settings.h"
#include "../terminal-runtime.h"
#include "../terminal-transports.h"
#include "../terminal-background-image.h"
#include "../terminal-bell.h"
#include "../terminal-bell-player.h"
#include "../../../shared/src/connection-runtime/inline-prompt.h"
#include "../../../elder-terms-file-transfer/src/file-transfer/wx-file-profile.h"

#include <cstdio>
#include <cstdlib>
#include <elder-terms/key-binding.h>
#include <elder-terms/settings/terminal-settings.h>
#include <elder-terms/settings/transfer-settings.h>
#include <elder-terms/terminal-color-filter.h>
#include <boxrig/gtk3/background_effect.h>
#include <utility>
#include <wx/frame.h>
#include <wx/filedlg.h>
#include <wx/msgdlg.h>
#include <wx/nativewin.h>
#include <wx/sizer.h>

namespace elder_terms {

struct WxWindowBlur {
  void *active = nullptr;
  boxrig_gtk3_background_effect *adapter = nullptr;
};

static constexpr char wx_window_blur_key[] = "elder-terms-wx-window-blur";

static WxWindowBlur *window_blur(GtkWindow *window) {
  auto *state = static_cast<WxWindowBlur *>(g_object_get_data(G_OBJECT(window), wx_window_blur_key));
  if (state) return state;
  state = new WxWindowBlur{};
  if (boxrig_gtk3_background_effect_create(window, nullptr, nullptr, &state->adapter) != BOXRIG_UI_OK) {
    delete state;
    return nullptr;
  }
  g_object_set_data_full(G_OBJECT(window), wx_window_blur_key, state, +[](gpointer data) {
    auto *owned = static_cast<WxWindowBlur *>(data);
    boxrig_gtk3_background_effect_destroy(owned->adapter);
    delete owned;
  });
  // The adapter retains the toplevel, so release it while GTK destroys the window.
  g_signal_connect(window, "destroy", G_CALLBACK(+[](GtkWidget *widget, gpointer) {
    g_object_set_data(G_OBJECT(widget), wx_window_blur_key, nullptr);
  }), nullptr);
  return state;
}

static guint binding_key_value(const boxrig_key_event &event) {
  if (event.key >= BOXRIG_KEY_F1 && event.key <= BOXRIG_KEY_F35)
    return GDK_KEY_F1 + event.key - BOXRIG_KEY_F1;
  if (event.key >= BOXRIG_KEY_KP_0 && event.key <= BOXRIG_KEY_KP_9)
    return GDK_KEY_KP_0 + event.key - BOXRIG_KEY_KP_0;
  switch (event.key) {
    case BOXRIG_KEY_ENTER: return GDK_KEY_Return;
    case BOXRIG_KEY_BACKSPACE: return GDK_KEY_BackSpace;
    case BOXRIG_KEY_TAB: return GDK_KEY_Tab;
    case BOXRIG_KEY_ESCAPE: return GDK_KEY_Escape;
    case BOXRIG_KEY_UP: return GDK_KEY_Up;
    case BOXRIG_KEY_DOWN: return GDK_KEY_Down;
    case BOXRIG_KEY_RIGHT: return GDK_KEY_Right;
    case BOXRIG_KEY_LEFT: return GDK_KEY_Left;
    case BOXRIG_KEY_HOME: return GDK_KEY_Home;
    case BOXRIG_KEY_END: return GDK_KEY_End;
    case BOXRIG_KEY_INSERT: return GDK_KEY_Insert;
    case BOXRIG_KEY_DELETE: return GDK_KEY_Delete;
    case BOXRIG_KEY_PAGE_UP: return GDK_KEY_Page_Up;
    case BOXRIG_KEY_PAGE_DOWN: return GDK_KEY_Page_Down;
    case BOXRIG_KEY_PAUSE: return GDK_KEY_Pause;
    case BOXRIG_KEY_PRINT_SCREEN: return GDK_KEY_Print;
    case BOXRIG_KEY_MENU: return GDK_KEY_Menu;
    case BOXRIG_KEY_KP_ADD: return GDK_KEY_KP_Add;
    case BOXRIG_KEY_KP_SUBTRACT: return GDK_KEY_KP_Subtract;
    case BOXRIG_KEY_KP_MULTIPLY: return GDK_KEY_KP_Multiply;
    case BOXRIG_KEY_KP_DIVIDE: return GDK_KEY_KP_Divide;
    case BOXRIG_KEY_KP_DECIMAL: return GDK_KEY_KP_Decimal;
    case BOXRIG_KEY_KP_ENTER: return GDK_KEY_KP_Enter;
    case BOXRIG_KEY_KP_EQUAL: return GDK_KEY_KP_Equal;
    default: break;
  }
  const auto codepoint = (event.modifiers & BOXRIG_MODIFIER_SHIFT) && event.shifted_codepoint ?
      event.shifted_codepoint : event.codepoint;
  return codepoint ? gdk_unicode_to_keyval(codepoint) : GDK_KEY_VoidSymbol;
}

static bool binding_matches(const std::optional<KeyBinding> &binding, const boxrig_key_event &event) {
  if (!binding) return false;
  const guint modifiers = ((event.modifiers & BOXRIG_MODIFIER_CONTROL) ? GDK_CONTROL_MASK : 0) |
      ((event.modifiers & BOXRIG_MODIFIER_SHIFT) ? GDK_SHIFT_MASK : 0) |
      ((event.modifiers & BOXRIG_MODIFIER_ALT) ? GDK_MOD1_MASK : 0) |
      ((event.modifiers & BOXRIG_MODIFIER_SUPER) ? GDK_SUPER_MASK : 0) |
      ((event.modifiers & BOXRIG_MODIFIER_META) ? GDK_META_MASK : 0) |
      ((event.modifiers & BOXRIG_MODIFIER_HYPER) ? GDK_HYPER_MASK : 0);
  return key_binding_matches(*binding, binding_key_value(event), static_cast<GdkModifierType>(modifiers));
}

class GtkTerminalHost final : public TerminalHost {
  std::shared_ptr<TerminalDispatcher> loop = terminal_dispatcher();
  GtkWidget *box = nullptr;
  GtkWidget *attachment = nullptr;
  TerminalRuntime *runtime = nullptr;
  TerminalLogState *log = nullptr;
  TerminalBellState *bell = nullptr;
  TerminalBellPlayer *bell_player = nullptr;
  wxFileDialog *auto_transfer_chooser = nullptr;
  bool audible_bell = true;
  TerminalKeyBindings key_bindings;
  TerminalColorFilterContext colors{};
  TerminalBackgroundSettings background_settings{TerminalBackgroundMode::opaque, 80, {0, 0, 0}, 0,
      TerminalCellBackgroundMode::transparent};
  TerminalBackgroundImageSettings image_settings{"", 100, TerminalBackgroundImageFit::cover};
  TerminalBackgroundImagePtr background_image;
  GCancellable *image_cancel = nullptr;
  std::shared_ptr<bool> alive = std::make_shared<bool>(true);
  GtkWindow *blur_window = nullptr;
  std::shared_ptr<WxTransferWindow *> files = std::make_shared<WxTransferWindow *>(nullptr);
  wxWindow *panel = nullptr;
  int command_on_release = 0;
  std::optional<TerminalTabCommand> group_command;
  boxrig_key group_key = BOXRIG_KEY_NONE;
  uint32_t group_codepoint = 0;

  bool route_group_key(const boxrig_key_event &key) {
    if (group_command && group_key == key.key && group_codepoint == key.codepoint) {
      if (key.action == BOXRIG_KEY_RELEASE) {
        if (grouped) request_tab_command(*panel, *group_command);
        group_command.reset();
      }
      if (key.action != BOXRIG_KEY_PRESS) return true;
      group_command.reset();
    }
    if (!grouped || key.action != BOXRIG_KEY_PRESS) return false;
    if (binding_matches(key_bindings.previous_tab, key)) group_command = TerminalTabCommand::previous;
    else if (binding_matches(key_bindings.next_tab, key)) group_command = TerminalTabCommand::next;
    else if (binding_matches(key_bindings.move_tab_up, key)) group_command = TerminalTabCommand::move_up;
    else if (binding_matches(key_bindings.move_tab_down, key)) group_command = TerminalTabCommand::move_down;
    else if (binding_matches(key_bindings.undock, key)) group_command = TerminalTabCommand::undock;
    else return false;
    group_key = key.key;
    group_codepoint = key.codepoint;
    return true;
  }
  std::shared_ptr<InlinePromptController> prompt;
  std::function<void()> closed;
  std::function<bool()> open_when_ready;
  std::optional<TerminalDisplaySettings> initial_grid;
  bool stopping = false;
  bool prompting = false;
  bool preserve_window = false;
  bool trim_block_copy = true;
  bool starting_shell = false;
  bool auto_close = true;
  TerminalConnectionKind kind = TerminalConnectionKind::local_shell;

  void report_connection(std::string reason) {
    if (disconnect_reason == reason) return;
    disconnect_reason = std::move(reason);
    if (signal) signal(TerminalSignal::connection);
  }

  void observe_connection(const TerminalConnectionState &state) {
    if (stopping) return;
    if (state.phase == TerminalConnectionPhase::connected) {
      report_connection(state.carrier_connected ? "" :
          _("Waiting for the serial carrier signal. The connection will resume automatically.").utf8_string());
      return;
    }
    if (state.phase == TerminalConnectionPhase::starting) {
      report_connection({});
      return;
    }
    if (state.phase != TerminalConnectionPhase::closed || state.generation == reported_closed_generation)
      return;
    reported_closed_generation = state.generation;
    if (state.cancelled) return;
    starting_shell = false;
    startup_keys.clear();
    if (state.operation_error || !state.operation_error_message.empty() ||
        state.spawn.state == BOXRIG_POSIX_PTY_SPAWN_FAILED) {
      const auto reason = !state.operation_error_message.empty() ? state.operation_error_message :
          g_strerror(state.operation_error ? state.operation_error : state.spawn.error_number);
      std::fprintf(stderr, "Terminal connection failed: %s\n", reason.c_str());
      report_connection(reason);
    } else if (auto_close && !serial_session) {
      stop();
    } else if (serial_session) {
      report_connection(_("Serial connection closed. Waiting for the device to become available.").utf8_string());
    } else if (kind == TerminalConnectionKind::ssh) {
      report_connection(_("SSH session ended.").utf8_string());
    } else if (kind == TerminalConnectionKind::telnet) {
      report_connection(_("TELNET session ended.").utf8_string());
    } else if (state.signal_number) {
      report_connection(wxString::Format(_("Local command terminated by signal %d."), state.signal_number).utf8_string());
    } else if (state.exit_code >= 0) {
      report_connection(wxString::Format(_("Local command exited with status %d."), state.exit_code).utf8_string());
    } else {
      report_connection(_("Local command ended.").utf8_string());
    }
  }
  using KeyEvent = std::unique_ptr<GdkEvent, decltype(&gdk_event_free)>;
  std::vector<KeyEvent> startup_keys;
  TerminalCursorSettings cursor{TerminalCursorShape::block, true};
  std::uint64_t reported_closed_generation = 0;

  GtkWindow *window() const {
    return GTK_WINDOW(gtk_widget_get_toplevel(box));
  }

  void clear_blur() {
    if (!blur_window) return;
    auto *state = static_cast<WxWindowBlur *>(g_object_get_data(G_OBJECT(blur_window), wx_window_blur_key));
    if (state && state->active == this) {
      boxrig_gtk3_background_effect_set(state->adapter, BOXRIG_UI_BACKGROUND_EFFECT_NONE, nullptr, 0);
      state->active = nullptr;
    }
    g_object_remove_weak_pointer(G_OBJECT(blur_window), reinterpret_cast<gpointer *>(&blur_window));
    blur_window = nullptr;
  }

  void sync_blur() {
    if (background_settings.mode != TerminalBackgroundMode::blur || !box ||
        !gtk_widget_get_mapped(box)) {
      clear_blur();
      return;
    }
    auto *top = gtk_widget_get_toplevel(box);
    if (!GTK_IS_WINDOW(top)) { clear_blur(); return; }
    if (blur_window != GTK_WINDOW(top)) {
      clear_blur();
      blur_window = GTK_WINDOW(top);
      g_object_add_weak_pointer(G_OBJECT(blur_window), reinterpret_cast<gpointer *>(&blur_window));
    }
    auto *state = window_blur(blur_window);
    if (!state) { g_warning("Cannot create terminal blur adapter"); return; }
    auto *widget = runtime ? GTK_WIDGET(terminal_runtime_widget(runtime)) : nullptr;
    boxrig_ui_background_effect_rectangle area{};
    if (widget && gtk_widget_get_mapped(widget) &&
        gtk_widget_translate_coordinates(widget, top, 0, 0, &area.x, &area.y)) {
      area.width = gtk_widget_get_allocated_width(widget);
      area.height = gtk_widget_get_allocated_height(widget);
    }
    const bool has_area = area.width > 0 && area.height > 0;
    if (boxrig_gtk3_background_effect_set(state->adapter, BOXRIG_UI_BACKGROUND_EFFECT_PREFER,
            has_area ? &area : nullptr, has_area ? 1 : 0) != BOXRIG_UI_OK) {
      g_warning("Cannot set terminal blur region");
      return;
    }
    state->active = this;
  }

  void finish_shell_startup() {
    if (!starting_shell || !connected || stopping) return;
    auto *widget = terminal_runtime_widget(runtime);
    boxrig_ui_input_state input{};
    if (boxrig_gtk3_terminal_widget_get_input_state(widget, &input) != BOXRIG_UI_OK ||
        input.phase != BOXRIG_UI_INPUT_ENABLED) return;
    starting_shell = false;
    // Keep IME, modifier and key-release handling on the same native path.
    // Never forward type-ahead to another tab, a prompt, or a new connection.
    for (const auto &event : startup_keys) {
      if (!gtk_widget_has_focus(GTK_WIDGET(widget)) || stopping) break;
      gtk_window_propagate_key_event(window(), &event->key);
    }
    startup_keys.clear();
  }

  GtkBox *content() const {
    // Include the menu, tab strip and status line in preserve-grid resizes.
    auto *root = gtk_bin_get_child(GTK_BIN(window()));
    return GTK_BOX(GTK_IS_BOX(root) ? root : box);
  }

  cardio::promise<void> disconnect() {
    if (prompt) cancel_inline_prompt(prompt);
    co_await terminal_runtime_disconnect(runtime);
    co_await stop_terminal_log_async(log);
    closed();
  }

  bool configure_display(const SettingsStore &store) {
    auto *widget = terminal_runtime_widget(runtime);
    const auto alignment = terminal_grid_vertical_alignment(store) == TerminalGridVerticalAlignment::top
        ? BOXRIG_UI_GRID_TOP : BOXRIG_UI_GRID_AUTO;
    if (boxrig_gtk3_terminal_widget_set_grid_padding(widget, terminal_padding_dip(store)) != BOXRIG_UI_OK ||
        boxrig_gtk3_terminal_widget_set_grid_alignment(widget, alignment) != BOXRIG_UI_OK ||
        boxrig_gtk3_terminal_widget_set_accessibility_enabled(widget, terminal_accessibility_enabled(store)) != BOXRIG_UI_OK)
      return false;
    const auto display = terminal_display_settings(store);
    initial_grid = display;
    const auto vision = terminal_color_vision_settings(store);
    const auto links = terminal_link_decorations(store);
    colors = {general_color_settings(store).background, terminal_color_filter(store), vision.profile,
        vision.strength / 100.0, {},
        links.regex == TerminalLinkDecoration::validated || links.osc8 == TerminalLinkDecoration::validated};
    background_settings = terminal_background_settings(store);
    image_settings = terminal_background_image_settings(store);
    return apply_terminal_font_and_history(runtime, store, display, std::nullopt);
  }

  bool configure_appearance(BoxrigGtk3TerminalWidget *widget) {
    auto *view = boxrig_gtk3_terminal_widget_view(widget);
    auto *terminal = boxrig_ui_model_terminal(boxrig_ui_view_model(view));
    if (!prepare_terminal_color_filter(&colors, terminal)) return false;
    const bool filtered = colors.dim_links || colors.background || colors.filter != TerminalColorFilter::none ||
        (colors.color_vision != TerminalColorVision::none && colors.color_vision_strength > 0);
    if (boxrig_ui_view_set_color_filter(view, filtered ? filter_terminal_colors : nullptr,
            filtered ? &colors : nullptr) != BOXRIG_UI_OK) return false;
    auto transparency = boxrig_ui_transparency_config_default();
    const bool alpha = background_settings.mode != TerminalBackgroundMode::opaque || background_image;
    transparency.request = alpha ? BOXRIG_UI_TRANSPARENCY_PREFERRED : BOXRIG_UI_TRANSPARENCY_OPAQUE;
    transparency.requested_scopes = BOXRIG_UI_TRANSPARENCY_VIEW_SURFACE;
    transparency.background_opacity = alpha ?
        static_cast<uint8_t>((background_settings.opacity * 255 + 50) / 100) : 255;
    const boxrig_ui_rgba tint{background_settings.tint.red, background_settings.tint.green,
        background_settings.tint.blue,
        static_cast<uint8_t>((background_settings.tint_opacity * 255 + 50) / 100)};
    if (boxrig_gtk3_terminal_widget_set_transparency(widget, &transparency) != BOXRIG_UI_OK ||
        boxrig_ui_view_set_cell_background_mode(view, background_settings.cell_mode == TerminalCellBackgroundMode::opaque
            ? BOXRIG_UI_CELL_BACKGROUND_OPAQUE_EXPLICIT : BOXRIG_UI_CELL_BACKGROUND_TRANSPARENT) != BOXRIG_UI_OK ||
        boxrig_ui_view_set_background_color(view, tint) != BOXRIG_UI_OK) return false;
    boxrig_ui_background_image native{};
    if (background_image) {
      native = {background_image->width, background_image->height, background_image->width * 4,
          background_image->rgba.size(), background_image->rgba.data(),
          static_cast<uint8_t>((image_settings.opacity * 255 + 50) / 100),
          image_settings.fit == TerminalBackgroundImageFit::contain ? BOXRIG_UI_BACKGROUND_CONTAIN :
          image_settings.fit == TerminalBackgroundImageFit::stretch ? BOXRIG_UI_BACKGROUND_STRETCH :
          BOXRIG_UI_BACKGROUND_COVER};
    }
    return boxrig_ui_view_set_background_image(view, background_image ? &native : nullptr) == BOXRIG_UI_OK;
  }

  void configure_cursor(boxrig_ui_view *view) {
    if (apply_terminal_selection_style(view) != BOXRIG_UI_OK ||
        boxrig_ui_view_set_rectangular_copy_policy(view, trim_block_copy
            ? BOXRIG_UI_RECTANGULAR_COPY_TRIM_TRAILING_SPACES
            : BOXRIG_UI_RECTANGULAR_COPY_PRESERVE_SPACES) != BOXRIG_UI_OK)
      g_warning("Cannot set terminal selection preferences");
    auto style = boxrig_ui_cursor_style_default();
    style.shape = cursor.shape == TerminalCursorShape::bar ? BOXRIG_UI_CURSOR_SHAPE_BAR :
        cursor.shape == TerminalCursorShape::underline ? BOXRIG_UI_CURSOR_SHAPE_UNDERLINE :
        BOXRIG_UI_CURSOR_SHAPE_BLOCK;
    style.presentation = BOXRIG_UI_CURSOR_PRESENTATION_FOCUSED;
    style.blink = cursor.blink ? BOXRIG_UI_CURSOR_BLINK_ENABLED : BOXRIG_UI_CURSOR_BLINK_STEADY;
    if (boxrig_ui_view_set_cursor_style(view, &style) != BOXRIG_UI_OK)
      g_warning("Cannot set terminal cursor");
  }

  void refresh_image() {
    if (image_cancel) {
      g_cancellable_cancel(image_cancel);
      g_clear_object(&image_cancel);
    }
    background_image.reset();
    if (!image_settings.path.empty()) {
      image_cancel = g_cancellable_new();
      load_terminal_background_image(image_settings.path, image_cancel,
          [this, owner = std::weak_ptr<bool>(alive)](TerminalBackgroundImagePtr image, std::string error) {
            if (owner.expired()) return;
            if (!error.empty()) {
              std::fprintf(stderr, "Background image: %s\n", error.c_str());
              return;
            }
            background_image = std::move(image);
            if (!configure_appearance(terminal_runtime_widget(runtime)))
              g_warning("Cannot set terminal background image");
            terminal_runtime_refresh(runtime);
          });
    }
  }

  bool apply_live(const SettingsStore &candidate) {
    if (stopping) return false;
    const auto previous = terminal_display_settings(settings);
    const auto changed_image = terminal_background_image_settings(candidate).path != image_settings.path;
    if (!configure_display(candidate)) return false;
    initial_grid.reset();
    const auto display = terminal_display_settings(candidate);
    if ((previous.height != display.height || previous.width != display.width) &&
        terminal_runtime_set_preferred_grid(runtime, display.height, display.width) != BOXRIG_UI_OK)
      return false;
    auto_close = general_auto_close(candidate);
    cursor = terminal_cursor_settings(candidate);
    trim_block_copy = terminal_block_copy_trim_trailing_spaces(candidate);
    preserve_window = terminal_font_zoom_mode(candidate) == TerminalFontZoomMode::preserve_window;
    if (changed_image) refresh_image();
    auto *widget = terminal_runtime_widget(runtime);
    if (!configure_appearance(widget)) return false;
    sync_blur();
    configure_cursor(boxrig_gtk3_terminal_widget_view(widget));
    configure_indicators(candidate);
    apply_terminal_bell_settings(bell, terminal_bell_settings(candidate));
    configure_actions(candidate);
    const auto text = terminal_text_settings(candidate, kind);
    terminal_runtime_request_input_settings(runtime, text);
    if (connected && terminal_runtime_connection_state(runtime).encoding != text.encoding)
      terminal_runtime_request_encoding(runtime, text.encoding);
    settings = candidate;
    apply_auto_zmodem();
    terminal_runtime_refresh(runtime);
    return true;
  }

  void apply_auto_zmodem() {
    if (!transfer_zmodem_autostart(settings)) {
      terminal_runtime_set_zmodem_auto_start(runtime, {});
      return;
    }
    terminal_runtime_set_zmodem_auto_start(runtime,
        [this](TerminalTransferDirection direction, cardio::cancellation cancellation)
            -> cardio::promise<std::optional<TerminalTransferRequest>> {
      if (stopping || cancellation.is_cancellation_requested()) co_return std::nullopt;
      std::vector<std::string> files;
      if (direction == TerminalTransferDirection::send) {
        wxFileDialog chooser(nullptr, _("Select files to send"), wxEmptyString, wxEmptyString,
                             wxFileSelectorDefaultWildcardStr,
                             wxFD_OPEN | wxFD_FILE_MUST_EXIST | wxFD_MULTIPLE);
        auto_transfer_chooser = &chooser;
        const auto result = chooser.ShowModal();
        auto_transfer_chooser = nullptr;
        if (result != wxID_OK || stopping || cancellation.is_cancellation_requested())
          co_return std::nullopt;
        wxArrayString selected;
        chooser.GetPaths(selected);
        for (const auto &path : selected) files.push_back(path.utf8_string());
        if (files.empty()) co_return std::nullopt;
      }
      TerminalTransferRequest request;
      request.protocol = TerminalTransferProtocol::zmodem;
      request.direction = direction;
      request.base_path = transfer_base_path(settings);
      request.source_file_uris = std::move(files);
      request.active = [this](bool active) {
        sending_text = active;
        send_status = active ? (kind == TerminalConnectionKind::local_shell ? "Transferring" :
            "ZMODEM transfer") : "";
        if (signal) signal(TerminalSignal::connection);
      };
      request.status = [this](const std::string &text) {
        send_status = text;
        if (signal) signal(TerminalSignal::connection);
      };
      request.progress = [this](TerminalTransferProgress progress) {
        if (!progress.fraction) return;
        send_status = wxString::Format(_("Transferring  %d%%"),
            static_cast<int>(*progress.fraction * 100)).utf8_string();
        if (signal) signal(TerminalSignal::connection);
      };
      request.finished = [this](bool success) {
        send_status = success ? _("Transfer complete").utf8_string() : _("Transfer failed").utf8_string();
        if (signal) signal(TerminalSignal::connection);
        if (!stopping && gtk_widget_get_mapped(box)) focus();
      };
      co_return request;
    });
  }

  void show_error(const wxString &title, const std::string &message) {
    if (stopping || message.empty()) return;
    // Present errors outside the terminal parser and its I/O callbacks.
    panel->CallAfter([this, owner = std::weak_ptr<bool>(alive), title, message] {
      if (owner.expired() || stopping) return;
      wxMessageBox(wxString::FromUTF8(message), title, wxOK | wxICON_ERROR, panel);
    });
  }

  void configure_links(const SettingsStore &store) {
    terminal_runtime_set_link_decorations(runtime, terminal_link_decorations(store));
    terminal_runtime_set_hyperlink_rules(runtime, store.hyperlink_actions_enabled,
        effective_hyperlink_action_rules(store), [this](TerminalHyperlinkResolution result) {
          if (result.action) result.error = spawn_terminal_command(std::move(result.action->command),
                                                                   std::move(result.action->arguments));
          show_error(_("Hyperlink command failed"), result.error);
        });
  }

  void configure_actions(const SettingsStore &store) {
    terminal_runtime_set_macro_rules(runtime, store.macro_rules,
        transfer_text_send_follow_return_code(store),
        [this](std::string command, std::vector<std::string> arguments) {
          show_error(_("Macro command failed"), spawn_terminal_command(std::move(command), std::move(arguments)));
        },
        [this](std::string error) { show_error(_("Macro command failed"), error); });
    configure_links(store);
    toggle_log = [this](bool enabled) {
      if (stopping) return;
      set_explicit_setting_value(&settings, terminal_log_enabled_setting_key(), enabled);
      apply_terminal_log_settings(log, terminal_log_settings(settings));
    };
    const auto settings = terminal_log_settings(store);
    if (log) {
      apply_terminal_log_settings(log, settings);
      return;
    }
    log = create_terminal_log({
        .settings = settings,
        .now = {},
        .active = [this](bool active) {
          indicators[activity_indicator_index(ActivityIndicatorId::log)] = active;
          if (signal) signal(TerminalSignal::connection);
        },
        .warning = {},
    });
    terminal_runtime_set_output_callback(runtime, [this](auto raw, auto cooked) {
      // The first PTY output may precede the frame observing the connection.
      if (!connected && !stopping) {
        const auto state = terminal_runtime_connection_state(runtime);
        if (state.phase == TerminalConnectionPhase::connected && state.carrier_connected)
          set_terminal_log_connection_active(log, true);
      }
      write_terminal_log(log, raw, cooked);
    });
  }

  cardio::promise<SshUserPromptResponse> ask_ssh(
      const SshUserPrompt &question, cardio::cancellation cancellation) {
    if (stopping || !prompt) co_return SshUserPromptResponse{};
    InlinePromptRequest request{
        .title = question.title.empty() ? "SSH" : question.title,
        .message = question.message,
        .monospace_message = question.monospace_message,
        .accept_label = question.kind == SshUserPromptKind::host_key
                            ? "Accept" : "Connect",
        .cancel_label = "Cancel",
        .initial_text = question.initial_text,
        .input_required = question.input_required,
        .echo = question.echo,
        .cancel_visible = true,
        .accept_visible = question.accept_visible,
        .alternative_label = "Reset and Connect",
        .alternative_visible = question.host_key_reset_available,
    };
    prompting = true;
    auto pending = prompt_inline_async(prompt, std::move(request), cancellation);
    auto response = co_await pending;
    prompting = false;
    if (!stopping) focus();
    co_return SshUserPromptResponse{
        response.accepted, std::move(response.text), response.alternative};
  }

  bool send_text(TerminalTextSendSource source) {
    if (stopping || !connected || sending_text || prompting) return false;
    return terminal_runtime_start_text_send(runtime, {
        .source = std::move(source),
        .text_settings = terminal_text_settings(settings, kind),
        .follow_return_code = transfer_text_send_follow_return_code(settings),
        .bytes_per_second = static_cast<std::uint64_t>(transfer_text_send_bytes_per_second(settings)),
        .active = [this](bool active) {
          sending_text = active;
          send_status = active ? _("Sending text").utf8_string() : "";
          if (signal) signal(TerminalSignal::connection);
        },
        .status = [this](const std::string &message) {
          send_status = message;
          if (signal) signal(TerminalSignal::connection);
        },
        .progress = [this](TerminalTransferProgress progress) {
          if (!progress.fraction) return;
          const auto label = wxString::Format(_("Sending text  %d%%"),
              static_cast<int>(*progress.fraction * 100)).utf8_string();
          if (label == send_status) return;
          send_status = label;
          if (signal) signal(TerminalSignal::connection);
        },
        .finished = [this](bool success) {
          if (!success) send_status = _("Text send failed").utf8_string();
          if (signal) signal(TerminalSignal::connection);
          if (!stopping && gtk_widget_get_mapped(box)) focus();
        },
    });
  }

  void request_paste(GdkAtom selection) {
    if (stopping || !connected || sending_text || prompting) return;
    struct Pending {
      GtkTerminalHost *host;
      std::weak_ptr<bool> owner;
      std::uint64_t generation;
    };
    auto *pending = new Pending{this, alive, terminal_runtime_connection_state(runtime).generation};
    auto *clipboard = gtk_widget_get_clipboard(box, selection);
    gtk_clipboard_request_text(clipboard, +[](GtkClipboard *, const gchar *text, gpointer data) {
      std::unique_ptr<Pending> request(static_cast<Pending *>(data));
      if (!text || !*text || request->owner.expired()) return;
      auto &host = *request->host;
      if (host.stopping || request->generation != terminal_runtime_connection_state(host.runtime).generation) return;
      host.send_text(TerminalTextSendBufferSource{text});
    }, pending);
  }

  void clipboard(boxrig_ui_view_action action) {
    const auto status = boxrig_gtk3_terminal_widget_apply_view_action(
        terminal_runtime_widget(runtime), &action);
    if (status != BOXRIG_UI_OK && status != BOXRIG_UI_UNAVAILABLE)
      g_warning("Clipboard action failed: %d", status);
    focus();
  }

public:
  ~GtkTerminalHost() override {
    if (auto_transfer_chooser) auto_transfer_chooser->EndModal(wxID_CANCEL);
    clear_blur();
    if (box) g_signal_handlers_disconnect_by_data(box, this);
    *alive = false;
    if (image_cancel) {
      g_cancellable_cancel(image_cancel);
      g_object_unref(image_cancel);
    }
    destroy_terminal_bell(bell);
    destroy_terminal_bell_player(bell_player);
    if (prompt) cancel_inline_prompt(prompt);
    if (runtime) destroy_terminal_runtime(runtime);
    destroy_terminal_log(log);
  }

  bool start(wxWindow &parent, const TerminalSource &source,
             std::function<void()> on_close, std::span<const std::uint8_t> checkpoint) {
    panel = &parent;
    lifetime = alive;
    std::optional<TerminalConnectionProfile> remote;
    SettingsStore remote_store;
    if (const auto *profile = std::get_if<RemoteConnectionProfile>(&source)) {
      if (profile->draft) {
        remote_store = *profile->draft;
      } else {
        auto loaded = load_settings(
            SettingsLoadOptions{
                .config_path = profile->path,
                .startup_config_path = std::nullopt,
                .global_config_path = profile->global_path.empty()
                    ? default_global_config_path() : profile->global_path,
            }, 12.0);
        if (!loaded.loaded) return false;
        remote_store = std::move(loaded.store);
      }
      remote = terminal_connection_profile(remote_store);
      bool destination_valid = false;
      if (remote) {
        switch (remote->kind) {
        case TerminalConnectionKind::ssh:
          destination_valid = !std::get<SshConnectionSettings>(
              remote->settings).endpoint.address.empty();
          break;
        case TerminalConnectionKind::telnet:
          destination_valid = !std::get<TelnetConnectionSettings>(
              remote->settings).address.empty();
          break;
        case TerminalConnectionKind::serial:
          destination_valid = !std::get<SerialConnectionSettings>(
              remote->settings).device.empty();
          break;
        case TerminalConnectionKind::local_shell: break;
        }
      }
      if (!destination_valid) {
        std::fputs("Cannot open remote connection profile\n", stderr);
        return false;
      }
      serial_session = remote->kind == TerminalConnectionKind::serial;
      configure_indicators(remote_store);
    }
    const auto &store = remote ? remote_store : std::get<SettingsStore>(source);
    this->settings = store;
    apply_settings = [this](const SettingsStore &candidate) { return apply_live(candidate); };
    starting_shell = !remote;
    auto_close = general_auto_close(store);
    if (remote) kind = remote->kind;
    cursor = terminal_cursor_settings(store);
    key_bindings = terminal_key_bindings(store);
    trim_block_copy = terminal_block_copy_trim_trailing_spaces(store);
    preserve_window = terminal_font_zoom_mode(store) == TerminalFontZoomMode::preserve_window;
    closed = std::move(on_close);
    box = gtk_box_new(GTK_ORIENTATION_VERTICAL, 0);
    g_signal_connect_after(box, "map", G_CALLBACK(+[](GtkWidget *, gpointer data) {
      static_cast<GtkTerminalHost *>(data)->sync_blur();
    }), this);
    g_signal_connect(box, "unmap", G_CALLBACK(+[](GtkWidget *, gpointer data) {
      static_cast<GtkTerminalHost *>(data)->clear_blur();
    }), this);
    g_signal_connect_after(box, "size-allocate", G_CALLBACK(+[](GtkWidget *, GtkAllocation *, gpointer data) {
      static_cast<GtkTerminalHost *>(data)->sync_blur();
    }), this);
    auto *native = new wxNativeWindow(&parent, wxID_ANY, box);
    if (!native->GetHandle()) return false;
    auto *sizer = new wxBoxSizer(wxVERTICAL);
    sizer->Add(native, 1, wxEXPAND);
    parent.SetSizer(sizer);
    auto *overlay = gtk_overlay_new();
    attachment = gtk_box_new(GTK_ORIENTATION_VERTICAL, 0);
    gtk_box_pack_start(GTK_BOX(box), overlay, TRUE, TRUE, 0);
    gtk_container_add(GTK_CONTAINER(overlay), attachment);
    gtk_drag_dest_set(attachment, GTK_DEST_DEFAULT_ALL, nullptr, 0, GDK_ACTION_COPY);
    gtk_drag_dest_add_uri_targets(attachment);
    g_signal_connect(attachment, "drag-data-received", G_CALLBACK(+[](GtkWidget *,
        GdkDragContext *context, gint, gint, GtkSelectionData *data, guint, guint time, gpointer user) {
      if (gtk_selection_data_get_target(data) != gdk_atom_intern_static_string("text/uri-list")) return;
      auto &host = *static_cast<GtkTerminalHost *>(user);
      std::vector<std::string> files;
      gchar **uris = gtk_selection_data_get_uris(data);
      for (gchar **item = uris; item && *item; ++item) {
        auto *file = g_file_new_for_uri(*item);
        char *path = g_file_get_path(file);
        if (path) files.emplace_back(path);
        g_free(path);
        g_object_unref(file);
      }
      g_strfreev(uris);
      const bool accepted = !host.stopping && host.connected && !files.empty();
      gtk_drag_finish(context, accepted, FALSE, time);
      if (!accepted) return;
      host.panel->CallAfter([&host, owner = std::weak_ptr<bool>(host.alive), files = std::move(files)] {
        if (owner.expired() || host.stopping || !host.connected) return;
        if (auto *frame = wxGetTopLevelParent(host.panel))
          show_wx_terminal_file_drop_menu(*frame, host,
              host.kind == TerminalConnectionKind::local_shell, files);
      });
    }), this);
    if (remote) {
      auto widgets = create_inline_prompt_widgets("wx_ssh_prompt");
      gtk_overlay_add_overlay(GTK_OVERLAY(overlay), widgets.panel);
      prompt = create_inline_prompt_controller(widgets);
    }
    gtk_widget_show_all(box);
    runtime = create_terminal_runtime(window(), content(), GTK_BOX(attachment),
                                      terminal_ambiguous_width(store), checkpoint);
    if (!runtime) return false;
    renderer_status = [this] { return terminal_renderer_status(terminal_runtime_widget(runtime)).tooltip; };
    if (!configure_display(store)) {
      std::fputs("Cannot apply terminal layout settings\n", stderr);
      return false;
    }
    bell_player = create_terminal_bell_player();
    bell = create_terminal_bell({
        .set_audible = [this](bool audible) { audible_bell = audible; },
        .cancel_playback = [this] { cancel_terminal_bell_playback(bell_player); },
        .play_file = [this](const std::filesystem::path &file) { return play_terminal_bell_file(bell_player, file); },
        .warning = [](std::string message) { std::fprintf(stderr, "%s\n", message.c_str()); },
    });
    apply_terminal_bell_settings(bell, terminal_bell_settings(store));
    configure_actions(store);
    dock = std::make_shared<WxDockSession>();
    dock->attachment = attachment;
    dock->runtime = runtime;
    dock->log = log;
    dock->restore_links = [this] { configure_links(settings); };
    if (!checkpoint.empty()) {
      initial_grid.reset();
      starting_shell = false;
    }
    terminal_runtime_set_host_callbacks(runtime, {
        .attached = [this](BoxrigGtk3TerminalWidget *widget) {
          auto *view = boxrig_gtk3_terminal_widget_view(widget);
          if (!configure_appearance(widget)) g_warning("Cannot set terminal appearance");
          sync_blur();
          configure_cursor(view);
          // wx knows about the wrapper, but the nested boxrig widget is the
          // keyboard and IME target. A renderer replacement also maps a new target.
          g_signal_connect_after(widget, "map", G_CALLBACK(+[](GtkWidget *target, gpointer data) {
            auto &host = *static_cast<GtkTerminalHost *>(data);
            if (!host.prompting && !host.stopping) gtk_widget_grab_focus(target);
          }), this);
          g_signal_connect(widget, "event", G_CALLBACK(+[](GtkWidget *target, GdkEvent *event, gpointer data) {
            auto &host = *static_cast<GtkTerminalHost *>(data);
            // The frame can already be active while the initial font and grid
            // are settling. boxrig discards old input when starting a PTY.
            if (host.starting_shell && !host.stopping) {
              if (event->type == GDK_FOCUS_CHANGE && !event->focus_change.in)
                host.startup_keys.clear();
              if (event->type == GDK_KEY_PRESS || event->type == GDK_KEY_RELEASE) {
                if (host.startup_keys.size() < BOXRIG_GTK3_NATIVE_INPUT_EVENTS_MAXIMUM)
                  host.startup_keys.emplace_back(gdk_event_copy(event), gdk_event_free);
                return static_cast<gboolean>(TRUE);
              }
            }
            if (event->type == GDK_BUTTON_PRESS && !host.prompting && !host.stopping &&
                !gtk_widget_has_focus(target)) gtk_widget_grab_focus(target);
            return FALSE;
          }), this);
          boxrig_gtk3_terminal_widget_set_key_router(widget,
              [](const boxrig_key_event *key, void *context) {
                auto *host = static_cast<GtkTerminalHost *>(context);
                if (key->key == BOXRIG_KEY_INSERT && key->modifiers == BOXRIG_MODIFIER_SHIFT) {
                  if (key->action == BOXRIG_KEY_PRESS) host->request_paste(GDK_SELECTION_CLIPBOARD);
                  return BOXRIG_INPUT_KEY_ROUTE_APPLICATION;
                }
                if (host->route_group_key(*key)) return BOXRIG_INPUT_KEY_ROUTE_APPLICATION;
                if (binding_matches(host->key_bindings.send_break, *key)) {
                  if (key->action == BOXRIG_KEY_PRESS && host->send_break) host->send_break();
                  return BOXRIG_INPUT_KEY_ROUTE_APPLICATION;
                }
                const bool increase = binding_matches(host->key_bindings.zoom_in, *key);
                if (increase || binding_matches(host->key_bindings.zoom_out, *key)) {
                  if (key->action == BOXRIG_KEY_PRESS)
                    wxQueueEvent(wxGetTopLevelParent(host->panel), new wxCommandEvent(wxEVT_MENU,
                        increase ? wxID_ZOOM_IN : wxID_ZOOM_OUT));
                  return BOXRIG_INPUT_KEY_ROUTE_APPLICATION;
                }
                if (route_terminal_shortcut(*host->panel, *key, host->command_on_release))
                  return BOXRIG_INPUT_KEY_ROUTE_APPLICATION;
                return terminal_runtime_route_selection_key(host->runtime, *key);
              }, this);
        },
        .title = [this](std::string title) {
          if (title_changed) title_changed(title);
        },
        .bell = [this] {
          if (audible_bell) gdk_display_beep(gtk_widget_get_display(GTK_WIDGET(terminal_runtime_widget(runtime))));
          else ring_terminal_bell(bell);
          if (signal) signal(TerminalSignal::bell);
        },
        .mouse = [this](const boxrig_mouse_event *event, const boxrig_ui_hit_test_result *hit) {
          if (event->button == BOXRIG_MOUSE_BUTTON_MIDDLE) {
            if (event->action == BOXRIG_MOUSE_PRESS) request_paste(GDK_SELECTION_PRIMARY);
            return BOXRIG_INPUT_MOUSE_ROUTE_APPLICATION;
          }
          if (event->button == BOXRIG_MOUSE_BUTTON_RIGHT && event->action == BOXRIG_MOUSE_RELEASE) {
            copy_link = {};
            if (auto text = terminal_runtime_link_text(runtime, *hit)) {
              copy_link = [text = std::move(*text)] {
                gtk_clipboard_set_text(gtk_clipboard_get(GDK_SELECTION_CLIPBOARD), text.c_str(), -1);
              };
            }
          }
          return route_terminal_pointer(*panel, *event) ? BOXRIG_INPUT_MOUSE_ROUTE_APPLICATION :
                                                        BOXRIG_INPUT_MOUSE_ROUTE_TERMINAL;
        },
        .transfer_runner = run_modem_session,
    });
    terminal_runtime_set_prepare_frame_callback(runtime, [this] {
      if (colors.filter != TerminalColorFilter::reverse_palette) return;
      auto *view = boxrig_gtk3_terminal_widget_view(terminal_runtime_widget(runtime));
      const auto previous = colors.reverse_palette;
      if (!prepare_terminal_color_filter(&colors, boxrig_ui_model_terminal(boxrig_ui_view_model(view)))) {
        g_warning("Cannot prepare terminal color palette");
      } else if (previous != colors.reverse_palette && boxrig_ui_view_invalidate_colors(view) != BOXRIG_UI_OK) {
        g_warning("Cannot update terminal color palette");
      }
    });
    refresh_image();
    can_copy = [this] {
      boxrig_ui_selection selection{};
      auto *view = boxrig_gtk3_terminal_widget_view(terminal_runtime_widget(runtime));
      return boxrig_ui_view_get_selection(view, &selection) && !selection.stale &&
          (selection.shape == BOXRIG_UI_SELECTION_RECTANGULAR ?
           selection.row_count && selection.visual_column_count : selection.range_valid);
    };
    check_paste = [this](std::function<void(bool)> result) {
      // Query formats only. The actual paste still checks the session
      // generation when the clipboard owner supplies the text.
      struct Query {
        GtkTerminalHost *host;
        std::weak_ptr<bool> owner;
        std::function<void(bool)> report;
      };
      auto *clipboard = gtk_widget_get_clipboard(box, GDK_SELECTION_CLIPBOARD);
      gtk_clipboard_request_targets(clipboard, +[](GtkClipboard *, GdkAtom *targets, gint count, gpointer data) {
        std::unique_ptr<Query> query(static_cast<Query *>(data));
        if (query->owner.expired()) return;
        const auto &host = *query->host;
        query->report(host.connected && !host.stopping && !host.sending_text && !host.prompting &&
                      targets && count > 0 && gtk_targets_include_text(targets, count));
      }, new Query{this, alive, std::move(result)});
    };
    can_break = [this] { return terminal_runtime_can_send_break(runtime); };
    send_break = [this] {
      if (!terminal_runtime_send_break(runtime, {
          .status = [this](std::string status) {
            send_status = std::move(status);
            if (signal) signal(TerminalSignal::connection);
          },
          .finished = [this](bool success) {
            if (send_status.empty()) send_status = success ? "BREAK sent" : "BREAK failed";
            if (signal) signal(TerminalSignal::connection);
          }})) {
        send_status = "BREAK unavailable";
        if (signal) signal(TerminalSignal::connection);
      }
    };
    zoom = [this](bool increase) {
      const auto status = terminal_runtime_visual_zoom(runtime,
          increase ? BOXRIG_FONT_ZOOM_INCREASE : BOXRIG_FONT_ZOOM_DECREASE, preserve_window);
      if (status != BOXRIG_UI_OK) g_warning("Terminal zoom: %d", status);
    };
    start_modem = [this](TerminalTransferRequest request) {
      return !stopping && terminal_runtime_start_transfer(runtime, std::move(request));
    };
    send_text_file = [this](std::string path) {
      auto *file = g_file_new_for_path(path.c_str());
      char *uri = g_file_get_uri(file);
      const bool started = send_text(TerminalTextSendFileSource{uri ? uri : ""});
      g_free(uri);
      g_object_unref(file);
      return started;
    };
    cancel_modem = [this] { terminal_runtime_cancel_transfer(runtime); };
    apply_auto_zmodem();
    terminal_runtime_set_changed_callback(runtime, [](void *context) {
      auto *host = static_cast<GtkTerminalHost *>(context);
      // A shell can draw its complete initial screen before its first
      // SIGWINCH. Start it with the actual grid, as the GTK launcher does.
      if (!host->stopping && host->open_when_ready && terminal_runtime_is_settled(host->runtime)) {
        // Cairo may present the new size before the next runtime pass
        // commits its pending grid action to the terminal.
        auto *widget = terminal_runtime_widget(host->runtime);
        boxrig_ui_layout_result layout{};
        std::size_t rows = 0, columns = 0;
        boxrig_terminal_size(boxrig_ui_view_terminal(boxrig_gtk3_terminal_widget_view(widget)),
                             &rows, &columns);
        if (boxrig_gtk3_terminal_widget_get_layout(widget, &layout) != BOXRIG_UI_OK ||
            rows != layout.rows || columns != layout.columns) return;
        // The first allocation of the wx frame establishes the normal-state
        // size. Request an explicit profile grid after that allocation, once.
        if (const auto grid = std::exchange(host->initial_grid, std::nullopt)) {
          if (terminal_runtime_set_preferred_grid(host->runtime, grid->height, grid->width) == BOXRIG_UI_OK)
            return;
          g_warning("Cannot apply terminal grid dimensions");
        }
        auto open = std::exchange(host->open_when_ready, {});
        if (!open()) {
          host->starting_shell = false;
          host->report_connection(_("Could not start the terminal connection.").utf8_string());
          return;
        }
      }
      if (host->dock->paused) return;
      const auto state = terminal_runtime_connection_state(host->runtime);
      host->set_connected(state.phase == TerminalConnectionPhase::connected && state.carrier_connected);
      host->finish_shell_startup();
      set_terminal_log_connection_active(host->log, host->connected);
      host->observe_connection(state);
    }, this);
    if (remote) {
      if (remote->kind == TerminalConnectionKind::ssh) {
        show_files = [this, profile = std::get<RemoteConnectionProfile>(source)] {
          if (!stopping)
            show_wx_shell_sftp(files, profile.path, settings, profile.known_hosts_file, terminal_runtime_authenticated_ssh(runtime));
        };
      }
      terminal_runtime_request_input_settings(runtime, remote->text_settings);
      TerminalSessionCallbacks callbacks;
      // A transport can keep forwarding data to another process long after
      // the original tab and its signal handlers have been destroyed.
      callbacks.activity = [this, owner = lifetime](ActivityIndicatorId id) {
        if (owner.expired() || stopping || !signal) return;
        if (id == ActivityIndicatorId::sd) signal(TerminalSignal::sent);
        if (id == ActivityIndicatorId::rd) signal(TerminalSignal::received);
      };
      callbacks.indicator_state = [this, owner = lifetime](ActivityIndicatorId id, bool active) {
        if (owner.expired() || stopping || !activity_indicator_is_serial_line(id)) return;
        indicators[activity_indicator_index(id)] = active;
        if (signal) signal(TerminalSignal::connection);
      };
      callbacks.ssh_prompt = [this, owner = lifetime](const SshUserPrompt &question,
                                                       cardio::cancellation cancellation) {
        if (owner.expired()) return cardio::resolved(SshUserPromptResponse{});
        return ask_ssh(question, cancellation);
      };
      const auto &profile = std::get<RemoteConnectionProfile>(source);
      AuthenticatedSshTransportOptions options{
          profile.known_hosts_file, {}, remote->ssh_proxy};
      auto request = remote->kind == TerminalConnectionKind::ssh
          ? make_ssh_transport_request(
                std::get<SshConnectionSettings>(remote->settings),
                remote->text_settings.encoding, callbacks, options)
          : remote->kind == TerminalConnectionKind::telnet
              ? make_telnet_transport_request(
                    std::get<TelnetConnectionSettings>(remote->settings),
                    remote->text_settings.encoding, callbacks, options)
              : make_serial_transport_request(
                    std::get<SerialConnectionSettings>(remote->settings),
                    remote->text_settings.encoding, callbacks);
      if (serial_session) dock->serial = request;
      reconnect = [this, request = std::move(request)] {
        if (stopping || !terminal_runtime_connect_transport(runtime, request)) return false;
        report_connection({});
        return true;
      };
      if (checkpoint.empty()) open_when_ready = reconnect;
      terminal_runtime_refresh(runtime);
      return true;
    }
    const auto settings = local_shell_connection_settings(store);
    terminal_runtime_request_input_settings(runtime, terminal_text_settings(store, TerminalConnectionKind::local_shell));
    TerminalLocalCommand command{
        .arguments = settings.argv,
        .terminal_type = settings.terminal_type,
        .activity = [this](bool outgoing) {
          if (signal) signal(outgoing ? TerminalSignal::sent : TerminalSignal::received);
        },
    };
    if (command.arguments.empty()) {
      const auto *shell = std::getenv("SHELL");
      command.arguments.emplace_back(shell && *shell ? shell : "/bin/sh");
    }
    reconnect = [this, command = std::move(command)] {
      if (stopping || !terminal_runtime_connect_local(runtime, command)) return false;
      starting_shell = true;
      report_connection({});
      return true;
    };
    if (checkpoint.empty()) open_when_ready = reconnect;
    terminal_runtime_refresh(runtime);
    return true;
  }

  bool moved() override {
    terminal_runtime_set_window(runtime, window(), content(), true);
    sync_blur();
    terminal_runtime_prepare_resize(runtime);
    terminal_runtime_refresh(runtime);
    return true;
  }

  void focus() override {
    if (!stopping && !prompting) gtk_widget_grab_focus(GTK_WIDGET(terminal_runtime_widget(runtime)));
  }

  void stop() override {
    if (stopping) return;
    stopping = true;
    cardio::fire_and_forget(disconnect());
  }

  void copy() override {
    clipboard({BOXRIG_UI_VIEW_ACTION_COPY, BOXRIG_UI_CLIPBOARD_TARGET_CLIPBOARD});
  }

  void paste() override {
    request_paste(GDK_SELECTION_CLIPBOARD);
  }
};

std::unique_ptr<TerminalHost> create_terminal_host(
    wxWindow &parent, const TerminalSource &source,
    std::function<void()> closed, std::span<const std::uint8_t> checkpoint) {
  auto host = std::make_unique<GtkTerminalHost>();
  if (!host->start(parent, source, std::move(closed), checkpoint)) return {};
  return host;
}

}
