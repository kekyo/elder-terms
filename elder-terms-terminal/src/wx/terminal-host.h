// elder-terms: A terminal application, inspired by personal computing in the 1990s.
// Copyright (c) Kouji Matsui. (@kekyo@mi.kekyo.net)
// Under MIT.
// https://github.com/kekyo/elder-terms/

#pragma once

#include "../terminal-transfer.h"
#include "../../../shared/src/connection-runtime/activity-indicator-id.h"
#include <elder-terms/settings/general-settings.h>
#include <elder-terms/settings/terminal-settings.h>
#include <elder-terms/settings/local-session-settings.h>
#include <filesystem>
#include <functional>
#include <memory>
#include <string>
#include <variant>
#include <span>
#include <cstdint>

class wxWindow;

namespace elder_terms {

struct WxDockSession;

/** A remote profile whose transport is resolved by the platform host. */
struct RemoteConnectionProfile {
  /** The requested connection INI file, empty for a new draft. */
  std::filesystem::path path;
  /** Optional known_hosts file for an isolated SSH test server. */
  std::string known_hosts_file;
  /** Launcher defaults to re-read on each connection or retry. */
  std::filesystem::path global_path = {};
  /** A frozen copy of edited settings for a trial connection, including inherited values. */
  std::shared_ptr<const SettingsStore> draft = {};
};

/** A local command or a saved connection requiring a transport. */
using TerminalSource = std::variant<SettingsStore, RemoteConnectionProfile>;

/** Events that affect a terminal's status line and title. */
enum class TerminalSignal {
  /** Connection or carrier availability changed. */
  connection,
  /** Bytes were successfully written to the peer. */
  sent,
  /** Bytes arrived from the peer. */
  received,
  /** The terminal parser received BEL. */
  bell
};

/** Per-session appearance retained while switching tabs or reconnecting. */
struct TerminalFrameSettings {
  /** Preset identifier or image file. */
  std::string icon = "default";
  /** Exterior and content colors, or system defaults. */
  GeneralColorSettings colors;
  /** Width in logical pixels, zero when hidden. */
  int border = 0;
  /** Whether to start without the full status bar. */
  bool compact = false;
  /** Visual BEL and receive strengths. */
  TerminalTitlebarEffectsSettings effects{TitlebarEffectStrength::medium, TitlebarEffectStrength::medium};
};

/** A live shell with a native display owned by the current UI thread. */
struct TerminalHost {
  /** Whether the current transport accepts input. */
  bool connected = false;
  /** Group key bindings are active only with multiple tabs in this window. */
  bool grouped = false;
  /** Whether this session exposes serial modem line states. */
  bool serial_session = false;
  /** Persistent states supplied by the transport and stream logger. */
  std::array<bool, activity_indicator_count()> indicators{};
  /** Appearance of the status lamps for this connection. */
  bool show_indicators = true;
  /** Optional replacement for the original green lamp. */
  std::optional<RgbColor> on_color;
  /** Optional replacement for the original unlit lamp. */
  std::optional<RgbColor> off_color;
  /** Window preferences from the most recent connection. */
  TerminalFrameSettings frame_settings;
  /**
   * Reads window preferences and lamp tints from the resolved profile.
   * @param store Effective connection settings.
   */
  void configure_indicators(const SettingsStore &store) {
#ifndef _WIN32
    frame_settings = {
        .icon = general_connection_icon(store),
        .colors = general_color_settings(store),
        .border = general_show_border(store) ? general_border_width(store) : 0,
        .compact = general_compact_mode(store),
        .effects = terminal_titlebar_effects_settings(store)};
#endif
    show_indicators = general_show_indicators(store);
    on_color = general_indicator_color(store);
    off_color = general_indicator_off_color(store);
  }
  /** Observes activity on the GUI thread, including inactive tabs. */
  std::function<void(TerminalSignal)> signal;
  /**
   * Records a transition, including those preceding window attachment.
   * @param value True once the transport is available.
   */
  void set_connected(bool value) {
    if (connected == value) return;
    connected = value;
    if (signal) signal(TerminalSignal::connection);
  }
  /** Updates the caption without replacing the title of an unrelated tab. */
  std::function<void(const std::string &)> title_changed;
  /** Opens the shared file browser when this terminal offers a file service. */
  std::function<void()> show_files;
  /** Starts sending one local text file through the terminal input stream. */
  std::function<bool(std::string)> send_text_file;
  /** Expires before callbacks that refer to this host can be called. */
  std::weak_ptr<bool> lifetime;
  /** Reserves the raw stream and notifies the caller once on completion. */
  std::function<bool(TerminalTransferRequest)> start_modem;
  /** Requests cancellation without closing the terminal. */
  std::function<void()> cancel_modem;
  /** Applies one visual font step after native input processing returns. */
  std::function<void(bool increase)> zoom;
  /** Whether the current selection can be copied. */
  std::function<bool()> can_copy;
  /** Asynchronously reports whether the active session can paste clipboard text. */
  std::function<void(std::function<void(bool)>)> check_paste;
  /** Copies the link under the pointer when the context menu was requested. */
  std::function<void()> copy_link;
  /** Checks transport support for a BREAK signal. */
  std::function<bool()> can_break;
  /** Requests one BREAK signal. */
  std::function<void()> send_break;
  /** Reports the current renderer, window system and fallback diagnostics. */
  std::function<std::string()> renderer_status;
  /** Optional platform support for handing off an active terminal. */
  std::shared_ptr<WxDockSession> dock;
  /** Last successfully applied live settings. */
  SettingsStore settings;
  /** Applies a validated candidate to this terminal without closing the session. */
  std::function<bool(const SettingsStore &)> apply_settings;
  /** Enables or suspends output logging for the current session. */
  std::function<void(bool)> toggle_log;
  /** Whether a text send is currently reserving terminal input. */
  bool sending_text = false;
  /** Latest status or percentage for text sent from a clipboard or file. */
  std::string send_status;
  /** Starts another connection on the retained terminal. False while busy. */
  std::function<bool()> reconnect;
  /** Reason a retained terminal is currently disconnected, or a final transport error. */
  std::string disconnect_reason;
  virtual ~TerminalHost() = default;
  /** Restores keyboard and IME input to the terminal. */
  virtual void focus() = 0;
  /**
   * Rebinds the native display to the panel's current top-level window.
   * @returns False to request rollback without disconnecting the shell.
   */
  virtual bool moved() = 0;
  /** Stops the shell. Completion is reported through the close callback. */
  virtual void stop() = 0;
  /** Copies the current selection to the system clipboard. */
  virtual void copy() = 0;
  /** Asks the terminal to paste the current system clipboard. */
  virtual void paste() = 0;
};

/**
 * Opens a connection and embeds its terminal in the supplied panel.
 * @param parent Panel which remains alive until the host is released.
 * @param source Local shell settings or the remote connection to open.
 * @param closed Notifies the owner exactly once after the connection closes.
 * The owner must defer disposal until the callback returns.
 * @param checkpoint Parser and screen image of an already running session, when importing.
 * @return The live host or an empty pointer if startup failed.
 */
std::unique_ptr<TerminalHost> create_terminal_host(
    wxWindow &parent, const TerminalSource &source,
    std::function<void()> closed, std::span<const std::uint8_t> checkpoint = {});

}
