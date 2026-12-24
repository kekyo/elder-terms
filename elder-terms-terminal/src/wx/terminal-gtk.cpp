// elder-terms: A terminal application, inspired by personal computing in the 1990s.
// Copyright (c) Kouji Matsui. (@kekyo@mi.kekyo.net)
// Under MIT.
// https://github.com/kekyo/elder-terms/

#include "terminal-host.h"
#include "terminal-shortcut.h"
#include "../terminal-runtime.h"

#include <cstdlib>
#include <wx/frame.h>
#include <wx/nativewin.h>
#include <wx/sizer.h>

namespace elder_terms {

class GtkTerminalHost final : public TerminalHost {
  cardio::dispatcher_group_glib group;
  cardio::dispatcher_host_glib_auto dispatcher{group};
  GtkWidget *box = nullptr;
  TerminalRuntime *runtime = nullptr;
  std::function<void()> closed;
  bool stopping = false;

  GtkWindow *window() const {
    return GTK_WINDOW(gtk_widget_get_toplevel(box));
  }

  cardio::promise<void> disconnect() {
    co_await terminal_runtime_disconnect(runtime);
    closed();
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
    if (runtime) destroy_terminal_runtime(runtime);
    group.shutdown();
  }

  bool start(wxWindow &parent, const LocalShellConnectionSettings &settings,
             std::function<void()> on_close) {
    closed = std::move(on_close);
    box = gtk_box_new(GTK_ORIENTATION_VERTICAL, 0);
    auto *native = new wxNativeWindow(&parent, wxID_ANY, box);
    if (!native->GetHandle()) return false;
    auto *sizer = new wxBoxSizer(wxVERTICAL);
    sizer->Add(native, 1, wxEXPAND);
    parent.SetSizer(sizer);
    gtk_widget_show(box);
    runtime = create_terminal_runtime(window(), GTK_BOX(box), GTK_BOX(box),
                                      TerminalAmbiguousWidth::narrow);
    if (!runtime) return false;
    terminal_runtime_set_host_callbacks(runtime, {
        .attached = [&parent](BoxrigGtk3TerminalWidget *widget) {
          boxrig_gtk3_terminal_widget_set_key_router(widget,
              [](const boxrig_key_event *key, void *context) {
                return route_terminal_shortcut(*static_cast<wxWindow *>(context), *key)
                    ? BOXRIG_INPUT_KEY_ROUTE_APPLICATION : BOXRIG_INPUT_KEY_ROUTE_TERMINAL;
              }, &parent);
        },
        .title = [&parent](std::string title) {
          static_cast<wxFrame *>(wxGetTopLevelParent(&parent))->SetTitle(wxString::FromUTF8(title));
        },
        .bell = {},
    });
    terminal_runtime_set_changed_callback(runtime, [](void *context) {
      auto *host = static_cast<GtkTerminalHost *>(context);
      const auto state = terminal_runtime_connection_state(host->runtime);
      if (state.phase == TerminalConnectionPhase::closed) host->stop();
    }, this);
    terminal_runtime_request_input_settings(runtime, {});
    TerminalLocalCommand command{
        .arguments = settings.argv,
        .terminal_type = settings.terminal_type,
    };
    if (command.arguments.empty()) {
      const auto *shell = std::getenv("SHELL");
      command.arguments.emplace_back(shell && *shell ? shell : "/bin/sh");
    }
    return terminal_runtime_connect_local(runtime, std::move(command));
  }

  bool moved() override {
    terminal_runtime_set_window(runtime, window(), GTK_BOX(box), true);
    terminal_runtime_prepare_resize(runtime);
    terminal_runtime_refresh(runtime);
    return true;
  }

  void focus() override {
    gtk_widget_grab_focus(GTK_WIDGET(terminal_runtime_widget(runtime)));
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
    clipboard({BOXRIG_UI_VIEW_ACTION_PASTE, BOXRIG_UI_CLIPBOARD_TARGET_CLIPBOARD});
  }
};

std::unique_ptr<TerminalHost> create_terminal_host(
    wxWindow &parent, const LocalShellConnectionSettings &settings,
    std::function<void()> closed) {
  auto host = std::make_unique<GtkTerminalHost>();
  if (!host->start(parent, settings, std::move(closed))) return {};
  return host;
}

}
