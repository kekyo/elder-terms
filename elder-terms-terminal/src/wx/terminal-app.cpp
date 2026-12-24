// elder-terms: A terminal application, inspired by personal computing in the 1990s.
// Copyright (c) Kouji Matsui. (@kekyo@mi.kekyo.net)
// Under MIT.
// https://github.com/kekyo/elder-terms/

#include "terminal-host.h"
#include "../../../elder-terms/src/wx-local-launcher.h"
#include "../../../elder-terms/src/connection-catalog.h"
#include "../../../elder-terms-file-transfer/src/file-transfer/wx-file-profile.h"
#include "terminal-shortcut.h"

#include <elder-terms/settings/local-session-settings.h>
#include <cstdio>
#include <filesystem>
#include <optional>
#include <wx/app.h>
#include <wx/button.h>
#include <wx/choice.h>
#include <wx/dialog.h>
#include <wx/textctrl.h>
#include <wx/frame.h>
#include <wx/menu.h>
#include <wx/panel.h>
#include <wx/sizer.h>
#include <wx/stattext.h>

namespace elder_terms {

static constexpr int move_terminal = wxID_HIGHEST + 1;
static constexpr int open_modem = wxID_HIGHEST + 3;
static constexpr int open_files = wxID_HIGHEST + 2;

bool route_terminal_shortcut(wxWindow &parent, const boxrig_key_event &event,
                             bool &open_on_release) {
  int id = wxID_NONE;
  const auto key = event.base_layout_codepoint ? event.base_layout_codepoint : event.codepoint;
  // The native router captures an application key until its release. If a
  // separate window takes focus first, the next ordinary 'f' can be lost.
  if (open_on_release && (key == 'f' || key == 'm') && event.action == BOXRIG_KEY_RELEASE) {
    open_on_release = false;
    wxQueueEvent(wxGetTopLevelParent(&parent), new wxCommandEvent(wxEVT_MENU, key == 'f' ? open_files : open_modem));
    return true;
  }
  if (event.key == BOXRIG_KEY_F6 && !event.modifiers) id = move_terminal;
  if (event.modifiers == (BOXRIG_MODIFIER_CONTROL | BOXRIG_MODIFIER_SHIFT)) {
    if (key == 'c') id = wxID_COPY;
    if (key == 'v') id = wxID_PASTE;
    if ((key == 'f' || key == 'm') && event.action == BOXRIG_KEY_PRESS) {
      open_on_release = true;
      return true;
    }
    if (key == 'w') id = wxID_CLOSE;
  }
  if (id == wxID_NONE) return false;
  // The current key callback borrows the widget. Complete it before moving
  // the native surface, changing focus or closing the connection.
  if (event.action == BOXRIG_KEY_PRESS)
    wxQueueEvent(wxGetTopLevelParent(&parent), new wxCommandEvent(wxEVT_MENU, id));
  return true;
}

class TerminalApp final : public wxApp {
  wxFrame *launcher = nullptr;
  wxFrame *frame = nullptr;
  wxPanel *panel = nullptr;
  std::unique_ptr<TerminalHost> terminal;
  std::optional<RemoteConnectionProfile> remote;
  bool stopping = false;

  void modem_transfer() {
    if (!terminal || !terminal->start_modem) return;
    // The transport can disconnect while the nested event loop is active.
    // Its frame must not destroy this stack-owned dialog on disconnect.
    wxDialog dialog(nullptr, wxID_ANY, _("Modem transfer"), wxDefaultPosition, wxDefaultSize,
                    wxDEFAULT_DIALOG_STYLE | wxDIALOG_NO_PARENT | wxRESIZE_BORDER);
    auto *content = new wxBoxSizer(wxVERTICAL);
    const auto gap = dialog.FromDIP(8);
    content->Add(new wxStaticText(&dialog, wxID_ANY,
        _("Send a file or receive into a directory. XMODEM receives as received.bin.")), 0, wxALL, gap);
    auto *path = new wxTextCtrl(&dialog, wxID_ANY);
    content->Add(path, 0, wxEXPAND | wxLEFT | wxRIGHT | wxBOTTOM, gap);
    auto *protocol = new wxChoice(&dialog, wxID_ANY);
    for (const auto &label : {_("Send XMODEM"), _("Send YMODEM"), _("Send ZMODEM"),
                              _("Receive XMODEM"), _("Receive YMODEM"), _("Receive ZMODEM")})
      protocol->Append(label);
    protocol->SetSelection(0);
    content->Add(protocol, 0, wxEXPAND | wxLEFT | wxRIGHT, gap);
    auto *message = new wxStaticText(&dialog, wxID_ANY, _("Enter an absolute path."),
                                     wxDefaultPosition, wxDefaultSize, wxST_NO_AUTORESIZE | wxST_ELLIPSIZE_END);
    content->Add(message, 0, wxEXPAND | wxALL, gap);
    auto *buttons = new wxBoxSizer(wxHORIZONTAL);
    auto *start = new wxButton(&dialog, wxID_ANY, _("&Transfer"));
    auto *cancel = new wxButton(&dialog, wxID_CANCEL);
    buttons->Add(start, 0, wxRIGHT, gap);
    buttons->Add(cancel);
    content->Add(buttons, 0, wxALIGN_RIGHT | wxLEFT | wxRIGHT | wxBOTTOM, gap);
    dialog.SetSizerAndFit(content);
    start->SetDefault();
    path->SetFocus();
    bool running = false;
    bool canceled = false;
    auto stop = [&] {
      if (!running) dialog.EndModal(wxID_CANCEL);
      else if (terminal && terminal->cancel_modem && !canceled) {
        canceled = true;
        cancel->Disable();
        terminal->cancel_modem();
      }
    };
    cancel->Bind(wxEVT_BUTTON, [&](wxCommandEvent &) { stop(); });
    dialog.Bind(wxEVT_CLOSE_WINDOW, [&](wxCloseEvent &) { stop(); });
    start->Bind(wxEVT_BUTTON, [&](wxCommandEvent &) {
      if (running || !terminal || !terminal->start_modem) return;
      if (!path_argument(path->GetValue()).is_absolute()) {
        message->SetLabel(_("An absolute file or directory path is required."));
        path->SetFocus();
        return;
      }
      const auto index = protocol->GetSelection();
      TerminalTransferRequest request;
      request.protocol = index % 3 == 0 ? TerminalTransferProtocol::xmodem :
          index % 3 == 1 ? TerminalTransferProtocol::ymodem : TerminalTransferProtocol::zmodem;
      if (index < 3) request.source_file_uris.push_back(path->GetValue().utf8_string());
      else {
        request.direction = TerminalTransferDirection::receive;
        request.base_path = path->GetValue().utf8_string();
      }
      request.status = [message](const std::string &text) { message->SetLabel(wxString::FromUTF8(text)); };
      request.finished = [&](bool succeeded) {
        running = false;
        dialog.SetTitle(succeeded ? _("Transfer complete") :
                        canceled ? _("Transfer canceled") : _("Transfer failed"));
        cancel->SetLabel(_("&Close"));
        cancel->Enable();
        cancel->SetFocus();
      };
      running = true;
      dialog.SetTitle(_("Transferring"));
      message->SetLabel(_("Waiting for the peer"));
      path->Disable();
      protocol->Disable();
      start->Disable();
      cancel->SetFocus();
      if (!terminal->start_modem(std::move(request))) {
        running = false;
        dialog.SetTitle(_("Transfer failed"));
        message->SetLabel(_("The connection is unavailable or busy."));
      }
    });
    dialog.ShowModal();
    if (!stopping && terminal) terminal->focus();
  }

  wxFrame *create_frame() {
    auto *window = new wxFrame(nullptr, wxID_ANY, "elder-terms");
    window->SetSizer(new wxBoxSizer(wxVERTICAL));
    auto *menu = new wxMenu();
    menu->Append(move_terminal, _("Move to new window\tF6"));
    menu->Append(wxID_COPY, _("Copy\tCtrl+Shift+C"));
    menu->Append(wxID_PASTE, _("Paste\tCtrl+Shift+V"));
    menu->Append(open_modem, _("Modem transfer...\tCtrl+Shift+M"));
    window->Bind(wxEVT_UPDATE_UI, [this](wxUpdateUIEvent &event) {
      event.Enable(!stopping && terminal && terminal->start_modem);
    }, open_modem);
    if (remote) {
      menu->Append(open_files, _("Open SFTP\tCtrl+Shift+F"));
      window->Bind(wxEVT_UPDATE_UI, [this](wxUpdateUIEvent &event) {
        event.Enable(!stopping && terminal && terminal->show_files);
      }, open_files);
    }
    if (remote) menu->Append(wxID_REFRESH, _("Reconnect\tCtrl+Shift+R"))->Enable(false);
    menu->Append(wxID_CLOSE, _("Close\tCtrl+Shift+W"));
    auto *bar = new wxMenuBar();
    bar->Append(menu, _("Terminal"));
    window->SetMenuBar(bar);
    window->Bind(wxEVT_MENU, [this, window](wxCommandEvent &event) {
      if (stopping || frame != window) return;
      if (!terminal) {
        if (event.GetId() == wxID_REFRESH && remote) retry();
        else if (event.GetId() == wxID_CLOSE) frame->Close();
        return;
      }
      switch (event.GetId()) {
        case move_terminal: move(); break;
        case open_modem: modem_transfer(); break;
        case open_files:
          if (terminal->show_files) terminal->show_files();
          break;
        case wxID_COPY: terminal->copy(); break;
        case wxID_PASTE: terminal->paste(); break;
        case wxID_CLOSE: frame->Close(); break;
        default: event.Skip(); break;
      }
    });
    window->Bind(wxEVT_CLOSE_WINDOW, [this, window](wxCloseEvent &) {
      if (stopping || frame != window) return;
      stopping = true;
      if (terminal) terminal->stop();
      else close_frame();
    });
    return window;
  }

  void restore_launcher() {
    if (launcher) {
      SetTopWindow(launcher);
      launcher->Show();
      launcher->Raise();
    }
  }

  void close_frame() {
    frame->Destroy();
    frame = nullptr;
    panel = nullptr;
    restore_launcher();
  }

  void disconnected(const std::string &reason) {
    frame->SetTitle(_("Disconnected") + " - elder-terms");
    auto *menu = frame->GetMenuBar();
    for (int id : {move_terminal, int(wxID_COPY), int(wxID_PASTE)}) menu->Enable(id, false);
    menu->Enable(wxID_REFRESH, true);
    frame->GetSizer()->Clear(true);
    panel = new wxPanel(frame);
    auto *content = new wxBoxSizer(wxVERTICAL);
    const auto gap = panel->FromDIP(12);
    auto *message = new wxStaticText(panel, wxID_ANY, reason.empty() ?
        _("The remote connection has closed.") : wxString::FromUTF8(reason));
    message->Wrap(frame->GetClientSize().x - 2 * gap);
    content->Add(message, 0, wxALL, gap);
    auto *button = new wxButton(panel, wxID_REFRESH, _("Reconnect"));
    button->Bind(wxEVT_BUTTON, [this](wxCommandEvent &) { retry(); });
    content->Add(button, 0, wxLEFT | wxRIGHT, gap);
    panel->SetSizer(content);
    frame->GetSizer()->Add(panel, 1, wxEXPAND);
    frame->Layout();
    button->SetFocus();
    stopping = false;
  }

  void retry() {
    if (terminal || stopping || !remote) return;
    auto *previous = frame;
    const auto source = *remote;
    if (open_terminal(source)) previous->Destroy();
    else {
      frame = previous;
      disconnected("Cannot reopen the connection. Check the saved settings.");
    }
  }

  void move() {
    auto *next = create_frame();
    next->SetTitle(frame->GetTitle());
    next->SetClientSize(next->FromDIP(frame->ToDIP(frame->GetClientSize())));
    // Keep the previous parent alive until the native move has succeeded.
    if (!panel->Reparent(next)) {
      next->Destroy();
      terminal->focus();
      return;
    }
    if (!terminal->moved()) {
      if (panel->Reparent(frame)) {
        if (!terminal->moved())
          std::fputs("Cannot restore terminal layout\n", stderr);
        next->Destroy();
        frame->Layout();
        terminal->focus();
        return;
      }
      // The panel still belongs to next. Destroying it would also destroy
      // the live native control. Keep that window and allow a further move.
      std::fputs("Cannot return terminal to its previous window\n", stderr);
    }
    auto *old = frame;
    old->GetSizer()->Detach(panel);
    frame = next;
    SetTopWindow(frame);
    frame->GetSizer()->Add(panel, 1, wxEXPAND);
    frame->Show();
    terminal->focus();
    old->Destroy();
  }

  bool open_terminal(const TerminalSource &source) {
    stopping = false;
    if (const auto *profile = std::get_if<RemoteConnectionProfile>(&source)) {
      const auto defaults = profile->global_path.empty()
          ? default_connection_directory().parent_path() / "global.ini" : profile->global_path;
      if (open_wx_file_profile(profile->path, defaults, [this] { restore_launcher(); })) return true;
      remote = *profile;
    } else remote.reset();
    frame = create_frame();
    // Native terminal controls own Tab and Return, including IME commits.
    panel = new wxPanel(frame, wxID_ANY, wxDefaultPosition, wxDefaultSize, 0);
    frame->GetSizer()->Add(panel, 1, wxEXPAND);
    frame->SetClientSize(frame->FromDIP(wxSize(800, 500)));
    terminal = create_terminal_host(*panel, source, [this] {
      const bool offer_retry = remote.has_value() && !stopping;
      stopping = true;
      // The final I/O completion can still be using the host on its stack.
      CallAfter([this, offer_retry] {
        const auto reason = terminal->disconnect_reason;
        terminal.reset();
        if (offer_retry) disconnected(reason);
        else close_frame();
      });
    });
    if (!terminal) {
      frame->Destroy();
      return false;
    }
    SetTopWindow(frame);
    frame->Show();
    terminal->focus();
    return true;
  }

  static std::filesystem::path path_argument(const wxString &argument) {
    // Windows paths must not pass through the ANSI code page.
    const auto name = argument.utf8_string();
    return std::filesystem::path(std::u8string(name.begin(), name.end()));
  }

public:
  bool OnInit() override {
    if ((argc == 2 || argc == 3) && argv[1] == "--launcher") {
      launcher = create_local_launcher(argc == 3 ? path_argument(argv[2]) : std::filesystem::path{},
          [this](const LocalShellConnectionSettings &settings) { return open_terminal(settings); },
          [this](const RemoteConnectionProfile &profile) { return open_terminal(profile); });
      SetTopWindow(launcher);
      launcher->Bind(wxEVT_DESTROY, [this](wxWindowDestroyEvent &event) {
        if (event.GetEventObject() == launcher) launcher = nullptr;
        event.Skip();
      });
      return true;
    }
    const auto defaults = create_settings_store(local_shell_connection_setting_definitions());
    if (argc == 1) return open_terminal(local_shell_connection_settings(defaults));
    if ((argc == 3 || argc == 4) && argv[1] == "-c") {
      const auto path = path_argument(argv[2]);
      auto loaded = load_local_shell_settings(path, defaults);
      if (loaded.status == LocalShellSettingsLoadStatus::connection_kind_mismatch) {
        wxString known_hosts;
        if (argc == 4 && (!argv[3].StartsWith("--test-ssh-known-hosts-file=", &known_hosts) ||
                          known_hosts.empty())) return false;
        return open_terminal(RemoteConnectionProfile{path, known_hosts.utf8_string()});
      }
      if (loaded.status != LocalShellSettingsLoadStatus::loaded) {
        std::fprintf(stderr, "Cannot open local connection: %s\n", loaded.error.c_str());
        return false;
      }
      if (argc == 3) return open_terminal(std::move(loaded.settings));
    }
    std::fputs("Usage: wx-terminal [-c CONNECTION.ini | --launcher [CONFIG_DIR]]\n", stderr);
    return false;
  }
};

}

wxIMPLEMENT_APP(elder_terms::TerminalApp);
