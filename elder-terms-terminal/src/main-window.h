// elder-terms: A terminal application, inspired by personal computing in the 1990s.
// Copyright (c) Kouji Matsui. (@kekyo@mi.kekyo.net)
// Under MIT.
// https://github.com/kekyo/elder-terms/

#pragma once

#include <array>
#include <functional>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <vector>

#include <gtk/gtk.h>
#include <boxrig/gtk3.h>

#include <cardio.h>

#include <elder-terms/settings.h>

#include "../../shared/src/connection-runtime/activity-indicator.h"
#include "../../shared/src/connection-runtime/activity-indicator-id.h"
#include "../../shared/src/connection-runtime/terminal-connection-phase.h"
#include "../../shared/src/connection-runtime/ssh/ssh-user-prompt.h"
#include "terminal-transfer.h"

namespace elder_terms {

struct TerminalRuntime;
struct InlinePromptController;
struct MainWindowTransferProgressState;

/**
 * Requests cancellation of the currently visible transfer.
 *
 * @returns True when an active transfer accepted the cancellation request.
 */
using MainWindowTransferCancelCallback = std::function<bool()>;

/**
 * Handles terminal context-menu Paste availability and selected text.
 */
struct MainWindowTerminalPasteCallbacks {
  /** Returns whether the current application state can start a text send. */
  std::function<bool()> can_paste;
  /** Receives non-empty UTF-8 text selected from the clipboard. */
  std::function<void(std::string utf8_text)> paste;
};

/** Handles terminal context-menu BREAK availability and activation. */
struct MainWindowTerminalBreakCallbacks {
  /** Returns whether current application state can send BREAK. */
  std::function<bool()> can_send;
  /** Requests one terminal BREAK action. */
  std::function<void()> send;
};

/**
 * Holds the GTK builder and required widgets from main-window.ui.
 */
struct MainWindow {
  /** Builder that owns loaded UI objects. */
  GtkBuilder *builder = nullptr;
  /** Top-level application window. */
  GtkWidget *window = nullptr;
  /** Screen retained for CSS providers after a docked window is destroyed. */
  GdkScreen *style_screen = nullptr;
  /** Whether this session supplies the native tray title and controls. */
  bool selected = true;
  /** Effective shortcuts for this session, shared by its terminal and tab list. */
  TerminalKeyBindings key_bindings;
  /** Header bar widget. */
  GtkWidget *header_bar = nullptr;
  /** Docked row using this session's title, palette and icon while attached. */
  GtkWidget *tab_row = nullptr;
  /** Connection icon at the start of the header bar. */
  GtkWidget *header_connection_icon = nullptr;
  /** Symbolic image inside the transfer button. */
  GtkWidget *transfer_button_image = nullptr;
  /** Symbolic image inside the application menu button. */
  GtkWidget *application_menu_button_image = nullptr;
  /** Single-line title that expands ahead of title-bar controls. */
  GtkWidget *header_title_label = nullptr;
  /** Custom title container that accepts the activity indicators. */
  GtkWidget *header_title_box = nullptr;
  /** Button that opens the file transfer menu. */
  GtkWidget *transfer_button = nullptr;
  /** Button that opens application-level commands. */
  GtkWidget *application_menu_button = nullptr;
  /** Menu item that opens the runtime settings dialog. */
  GtkWidget *settings_menu_item = nullptr;
  /** Requests the launcher-owned application information page. */
  GtkWidget *about_menu_item = nullptr;
  /** Root container inside the window. */
  GtkWidget *root_box = nullptr;
  /** Optional left border around the terminal window content. */
  GtkWidget *frame_start_border = nullptr;
  /** Optional right border around the terminal window content. */
  GtkWidget *frame_end_border = nullptr;
  /** Optional bottom border shown with side borders in compact mode. */
  GtkWidget *frame_bottom_border = nullptr;
  /** Scroller surrounding the terminal and scrollbar. */
  GtkWidget *terminal_scroller = nullptr;
  /** Overlay stacking disconnected status on top of the terminal. */
  GtkWidget *terminal_overlay = nullptr;
  /** Owned boxrig runtime; disconnect before releasing the window. */
  TerminalRuntime *runtime = nullptr;
  /** Box receiving the standard boxrig scroll container. */
  GtkWidget *terminal_attachment = nullptr;
  /** Current native terminal widget. */
  GtkWidget *terminal = nullptr;
  /** Overlay used to dim the terminal without changing the terminal background. */
  GtkWidget *terminal_dim_overlay = nullptr;
  /** Inline panel used for every SSH host-key and authentication prompt. */
  GtkWidget *ssh_prompt_panel = nullptr;
  /** Opaque background layer inside the SSH prompt panel. */
  GtkWidget *ssh_prompt_background = nullptr;
  /** Heading inside the SSH prompt panel. */
  GtkWidget *ssh_prompt_title_label = nullptr;
  /** Question text inside the SSH prompt panel. */
  GtkWidget *ssh_prompt_message_label = nullptr;
  /** Preformatted security context inside the SSH prompt panel. */
  GtkWidget *ssh_prompt_monospace_message_label = nullptr;
  /** Maskable response entry inside the SSH prompt panel. */
  GtkWidget *ssh_prompt_entry = nullptr;
  /** Button that rejects the active SSH prompt. */
  GtkWidget *ssh_prompt_cancel_button = nullptr;
  /** Button that resets a changed per-user SSH host key. */
  GtkWidget *ssh_prompt_alternative_button = nullptr;
  /** Button that accepts the active SSH prompt. */
  GtkWidget *ssh_prompt_accept_button = nullptr;
  /** Inline disconnected notice shown on the terminal surface. */
  GtkWidget *disconnected_notice = nullptr;
  /** Background layer inside the inline disconnected notice. */
  GtkWidget *disconnected_notice_background = nullptr;
  /** Label inside the inline disconnected notice. */
  GtkWidget *disconnected_notice_label = nullptr;
  /** Reconnection control inside the disconnected notice. */
  GtkWidget *reconnect_button = nullptr;
  /** Overlay container for transfer progress and cancellation controls. */
  GtkWidget *transfer_progress_overlay = nullptr;
  /** Inline transfer progress notice shown on the terminal surface. */
  GtkWidget *transfer_progress_notice = nullptr;
  /** Background layer inside the inline transfer progress notice. */
  GtkWidget *transfer_progress_notice_background = nullptr;
  /** Label inside the inline transfer progress notice. */
  GtkWidget *transfer_progress_notice_label = nullptr;
  /** Progress bar inside the inline transfer progress notice. */
  GtkWidget *transfer_progress_bar = nullptr;
  /** Button that requests cancellation of the active transfer. */
  GtkWidget *transfer_cancel_button = nullptr;
  /** Status bar container. */
  GtkWidget *status_bar = nullptr;
  /** Status text label. */
  GtkWidget *status_label = nullptr;
  /** Hidden fixture-only terminal grid-size label. */
  GtkWidget *fixture_grid_size_label = nullptr;
  /** Hidden fixture-only terminal scrollback-size label. */
  GtkWidget *fixture_scrollback_lines_label = nullptr;
  /** Hidden fixture-only native render and layout state. */
  GtkWidget *fixture_terminal_state_label = nullptr;
  /** Activity indicators shown in the status bar or title bar. */
  GtkWidget *activity_indicator_bar = nullptr;
  /** True while indicators occupy the title bar. */
  bool compact_mode = false;
  /** Owned screen provider scoped to the terminal header and its controls. */
  GtkCssProvider *header_provider = nullptr;
  /** Open runtime settings dialog receiving connection backgrounds. */
  GtkWidget *settings_dialog = nullptr;
  /** Root of the open settings widget receiving connection backgrounds. */
  GtkWidget *settings_widget_root = nullptr;
  /** Effective connection colors, also applied when opening settings. */
  GeneralColorSettings colors;
  /** CSS scope for this session's header and status bar controls. */
  std::string exterior_component_class;
  /** Provider applying the configured header-bar and status-bar background. */
  GtkCssProvider *exterior_background_provider = nullptr;
  /** Screen provider applying exterior-derived colors below exterior
   * surfaces. */
  GtkCssProvider *exterior_component_background_provider = nullptr;
  /** Provider applying the configured background to terminal overlay panels. */
  GtkCssProvider *overlay_background_provider = nullptr;
  /** Provider applying background-derived colors to content controls. */
  GtkCssProvider *component_background_provider = nullptr;
  /** Screen provider applying background-derived colors to popups. */
  GtkCssProvider *popup_component_background_provider = nullptr;
  /** Configured terminal background, retained across attachment changes. */
  std::optional<RgbColor> terminal_color;
  /** Activity indicator containers. */
  std::array<GtkWidget *, activity_indicator_count()> indicator_boxes{};
  /** Activity indicator images. */
  std::array<GtkWidget *, activity_indicator_count()> indicator_images{};
  /** Activity indicator labels. */
  std::array<GtkWidget *, activity_indicator_count()> indicator_labels{};
  /** True when the indicator should accept activity events. */
  std::array<bool, activity_indicator_count()> indicator_visible{};
  /** Owned original lit image, retained for tinting and restoring defaults. */
  GdkPixbuf *indicator_default_on_icon = nullptr;
  /** Owned original gray image, retained for restoring the inactive default. */
  GdkPixbuf *indicator_default_off_icon = nullptr;
  /** Applied active RGB color, or null for the original green image. */
  std::optional<guint32> indicator_color;
  /** Applied inactive RGB color, or null for the original gray image. */
  std::optional<guint32> indicator_off_color;
  /** Owned shared lit indicator pixbuf. */
  GdkPixbuf *indicator_on_icon = nullptr;
  /** Owned shared inactive indicator pixbuf. */
  GdkPixbuf *indicator_off_icon = nullptr;
  /** Activity indicator runtime states. */
  std::array<ActivityIndicatorWidget, activity_indicator_count()> indicators{};
  /** Active transfer progress pulse timeout, or 0 when not pulsing. */
  guint transfer_progress_pulse_source = 0;
  /** Title without transient connection-state suffixes. */
  std::string base_title = "elder-terms-terminal";
  /** True while the backend connection is currently active. */
  bool connection_active = false;
  /** True when the terminal may accept input and own keyboard focus. */
  bool terminal_interactive = false;
  /** Current backend connection lifecycle phase. */
  TerminalSessionConnectionPhase connection_phase =
      TerminalSessionConnectionPhase::disconnected;
  /** Shared inline controller for SSH prompt signals and pending responses. */
  std::shared_ptr<InlinePromptController> ssh_prompt;
  /** Stable controller for transfer progress actions. */
  std::shared_ptr<MainWindowTransferProgressState> transfer_progress_state;
};

/**
 * Loads the main GTK window from the executable-adjacent UI file.
 *
 * @param ambiguous_width Column width used when creating the terminal.
 * @returns Loaded window widgets, or std::nullopt after logging an error.
 */
std::optional<MainWindow> load_main_window(TerminalAmbiguousWidth ambiguous_width,
    std::span<const std::uint8_t> checkpoint = {});

/**
 * Applies optional connection colors to the window and terminal.
 *
 * @param main_window Main window containing the exterior and terminal widgets.
 * @param settings Effective optional RGB colors.
 */
void set_main_window_colors(MainWindow *main_window,
                            const GeneralColorSettings &settings);

/**
 * Applies shared active and inactive tints without resetting current activity.
 * @param main_window Window owning indicator images and states.
 * @param settings Effective indicator visibility and colors.
 */
void apply_main_window_indicator_settings(MainWindow *main_window, const SettingsStore &settings);

/**
 * Registers the open runtime settings dialog for connection color updates.
 *
 * @param main_window Main window owning the connection color providers.
 * @param dialog Open GtkDialog, or null after it is destroyed.
 * @param settings_root Root settings widget, or null after it is destroyed.
 */
void set_main_window_settings_dialog(
    MainWindow *main_window, GtkWidget *dialog,
    GtkWidget *settings_root);

/**
 * Configures Paste handling for the terminal context menu.
 *
 * @param main_window Main window containing the terminal context menu.
 * @param callbacks Paste availability and text callbacks.
 */
void set_main_window_terminal_paste_callbacks(
    MainWindow *main_window, MainWindowTerminalPasteCallbacks callbacks);

/**
 * Configures BREAK handling for the terminal context menu.
 *
 * @param main_window Main window containing the terminal context menu.
 * @param callbacks BREAK availability and activation callbacks.
 */
void set_main_window_terminal_break_callbacks(
    MainWindow *main_window, MainWindowTerminalBreakCallbacks callbacks);

/**
 * Restores widget identity, context menu and colors after runtime attachment.
 * @param main_window Stable application window state.
 */
void attach_main_window_terminal(MainWindow *main_window);

/**
 * Routes application clipboard shortcuts at the native key transition boundary.
 * @param main_window Window owning clipboard callbacks.
 * @param event Borrowed portable key event.
 * @return Application for a clipboard shortcut, otherwise terminal routing.
 */
boxrig_input_key_route route_main_window_terminal_key(MainWindow *main_window, const boxrig_key_event &event);

/**
 * Routes middle-button paste and the terminal context menu.
 * @param main_window Window owning clipboard and menu callbacks.
 * @param event Borrowed portable pointer event.
 * @param hit Current hit associated with the event, including link metadata.
 * @return Application for a handled button, otherwise terminal routing.
 */
boxrig_input_mouse_route route_main_window_terminal_mouse(MainWindow *main_window, const boxrig_mouse_event &event,
    const boxrig_ui_hit_test_result &hit);

/**
 * Records activity against one status-bar activity indicator.
 *
 * @param main_window Main window containing the indicator widgets.
 * @param indicator Indicator slot to blink.
 */
void note_main_window_activity(MainWindow *main_window,
                               ActivityIndicatorId indicator);

/**
 * Records decoded terminal output for the titlebar receive effect.
 * @param main_window Window receiving normal terminal output.
 * @param bytes Borrowed UTF-8 bytes, including terminal controls.
 * @remarks Empty or BEL-only input leaves the current cycle and its remembered
 * reception untouched. Binary transfers use their separate activity route.
 */
void note_main_window_output(MainWindow *main_window, std::span<const unsigned char> bytes);

/**
 * Sets one status-bar activity indicator to an explicit state.
 *
 * @param main_window Main window containing the indicator widgets.
 * @param indicator Indicator slot to update.
 * @param active True to show the lit icon.
 */
void set_main_window_indicator_state(MainWindow *main_window,
                                     ActivityIndicatorId indicator,
                                     bool active);

/**
 * Updates the terminal presentation for a backend connection phase.
 *
 * @param main_window Main window containing the terminal terminal.
 * @param phase Current backend connection phase.
 */
void set_main_window_connection_phase(MainWindow *main_window,
                                      TerminalSessionConnectionPhase phase);

/**
 * Sets the failure reason retained by the disconnected terminal overlay.
 *
 * @param main_window Main window containing the disconnected notice.
 * @param message Backend failure reason.
 * @param kind Backend whose failure is being displayed.
 */
void set_main_window_connection_failure(MainWindow *main_window,
                                        const std::string &message,
                                        TerminalConnectionKind kind);

/**
 * Sets the reason for a completed session or a temporary carrier loss.
 * @param main_window Main window containing the disconnected notice.
 * @param message User-facing explanation retained until the next connection.
 */
void set_main_window_disconnected_message(MainWindow *main_window,
                                         const std::string &message);

/**
 * Updates the reconnect button and the overlay's native input handling.
 * @param main_window Main window containing the disconnected notice.
 * @param presentation Visibility and readiness derived from session state.
 */
void set_main_window_reconnect_presentation(
    MainWindow *main_window, TerminalReconnectPresentation presentation);

/**
 * Updates only the terminal interactive/read-only presentation.
 *
 * @param main_window Main window containing the terminal terminal.
 * @param interactive True when terminal input should be accepted and fully bright.
 */
void set_main_window_terminal_interactive(MainWindow *main_window,
                                          bool interactive);

/**
 * Gives keyboard focus to terminal when its current presentation is interactive.
 *
 * @param main_window Main window containing the terminal terminal.
 * @remarks Hidden, unmapped, and read-only terminal states are left unchanged.
 */
void focus_main_window_terminal_if_interactive(MainWindow *main_window);

/** Reports whether the view owns a nonempty linear or rectangular text selection. */
bool terminal_widget_has_selected_text(BoxrigGtk3TerminalWidget *terminal);

/**
 * Displays one SSH question as an overlay on the dimmed terminal surface.
 *
 * @param main_window Main window containing the terminal overlay.
 * @param prompt Host-key or authentication question to display.
 * @param cancellation Cancellation signal owned by the SSH session.
 * @returns User response, or a rejected response after cancellation.
 */
cardio::promise<SshUserPromptResponse> prompt_main_window_ssh_async(
    MainWindow *main_window, const SshUserPrompt &prompt,
    cardio::cancellation cancellation);

/**
 * Rejects and hides any active SSH prompt.
 *
 * @param main_window Main window containing the terminal overlay.
 */
void cancel_main_window_ssh_prompt(MainWindow *main_window);

/**
 * Updates transfer progress notice visibility.
 *
 * @param main_window Main window containing the terminal overlay.
 * @param visible True when the transfer progress notice should be shown.
 */
void set_main_window_transfer_progress_visible(MainWindow *main_window,
                                               bool visible);

/**
 * Updates the transfer progress bar mode and value.
 *
 * @param main_window Main window containing the transfer progress bar.
 * @param progress Transfer progress presentation state.
 */
void set_main_window_transfer_progress(MainWindow *main_window,
                                       TerminalTransferProgress progress);

/**
 * Configures the action invoked by the transfer progress Cancel button.
 *
 * @param main_window Main window containing the transfer progress overlay.
 * @param callback Callback that requests cancellation of the active transfer.
 */
void set_main_window_transfer_cancel_callback(
    MainWindow *main_window, MainWindowTransferCancelCallback callback);

/**
 * Updates transfer button visibility.
 *
 * @param main_window Main window containing the header bar.
 * @param visible True when transfer actions should be shown.
 */
void set_main_window_transfer_button_visible(MainWindow *main_window,
                                             bool visible);

/**
 * Updates transfer button sensitivity.
 *
 * @param main_window Main window containing the header bar.
 * @param sensitive True when transfer actions can be selected.
 */
void set_main_window_transfer_button_sensitive(MainWindow *main_window,
                                               bool sensitive);

/**
 * Updates the status-bar text.
 *
 * @param main_window Main window containing the status label.
 * @param text Status text.
 */
void set_main_window_status_text(MainWindow *main_window,
                                 const std::string &text);

/**
 * Moves activity indicators between the status bar and title bar.
 *
 * @remarks Compact mode targets 75% of the themed title-bar height while
 * retaining enough space for its icons and labels.
 *
 * @param main_window Window whose layout is changed.
 * @param compact_mode True to hide the status bar and show title indicators.
 */
void set_main_window_compact_mode(MainWindow *main_window, bool compact_mode);

/**
 * Updates the main window title.
 *
 * @param main_window Main window containing the window and header bar widgets.
 * @param title Window title to show.
 */
void set_main_window_title(MainWindow *main_window, const std::string &title);

/**
 * Updates which activity indicators are visible for a connection kind.
 *
 * @param main_window Main window containing the indicator widgets.
 * @param kind Selected terminal connection kind.
 */
void set_main_window_activity_indicator_connection_kind(
    MainWindow *main_window, TerminalConnectionKind kind);

/**
 * Controls whether blink activity indicators stay lit until reset.
 *
 * @param main_window Main window containing the indicator widgets.
 * @param latch True to latch RD and SD activity for integration tests.
 * @remarks Normal runtime behavior keeps this disabled.
 */
void set_main_window_activity_indicators_latched(MainWindow *main_window,
                                                 bool latch);

/**
 * Stops activity indicators and clears their non-owning widget references.
 *
 * @param main_window Main window containing the indicator widgets.
 */
void deactivate_main_window_activity_indicators(MainWindow *main_window);

/**
 * Releases GTK resources owned by a loaded MainWindow.
 *
 * @param main_window Window handle to release.
 */
void release_main_window(MainWindow *main_window);

} // namespace elder_terms
