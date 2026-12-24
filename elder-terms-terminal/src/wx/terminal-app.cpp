// elder-terms: A terminal application, inspired by personal computing in the 1990s.
// Copyright (c) Kouji Matsui. (@kekyo@mi.kekyo.net)
// Under MIT.
// https://github.com/kekyo/elder-terms/

#include "terminal-host.h"
#include "terminal-shortcut.h"

#include <wx/app.h>
#include <wx/frame.h>
#include <wx/menu.h>
#include <wx/panel.h>
#include <wx/sizer.h>

namespace elder_terms {

static constexpr int move_terminal = wxID_HIGHEST + 1;

bool route_terminal_shortcut(wxWindow &parent, const boxrig_key_event &event) {
  int id = wxID_NONE;
  if (event.key == BOXRIG_KEY_F6 && !event.modifiers) id = move_terminal;
  if (event.modifiers == (BOXRIG_MODIFIER_CONTROL | BOXRIG_MODIFIER_SHIFT)) {
    const auto key = event.base_layout_codepoint ? event.base_layout_codepoint : event.codepoint;
    if (key == 'c') id = wxID_COPY;
    if (key == 'v') id = wxID_PASTE;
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
  wxFrame *frame = nullptr;
  wxPanel *panel = nullptr;
  std::unique_ptr<TerminalHost> terminal;
  bool stopping = false;

  wxFrame *create_frame() {
    auto *window = new wxFrame(nullptr, wxID_ANY, "elder-terms");
    window->SetSizer(new wxBoxSizer(wxVERTICAL));
    auto *menu = new wxMenu();
    menu->Append(move_terminal, _("Move to new window\tF6"));
    menu->Append(wxID_COPY, _("Copy\tCtrl+Shift+C"));
    menu->Append(wxID_PASTE, _("Paste\tCtrl+Shift+V"));
    menu->Append(wxID_CLOSE, _("Close\tCtrl+Shift+W"));
    auto *bar = new wxMenuBar();
    bar->Append(menu, _("Terminal"));
    window->SetMenuBar(bar);
    window->Bind(wxEVT_MENU, [this](wxCommandEvent &event) {
      if (stopping) return;
      switch (event.GetId()) {
        case move_terminal: move(); break;
        case wxID_COPY: terminal->copy(); break;
        case wxID_PASTE: terminal->paste(); break;
        case wxID_CLOSE: frame->Close(); break;
        default: event.Skip(); break;
      }
    });
    window->Bind(wxEVT_CLOSE_WINDOW, [this](wxCloseEvent &) {
      if (stopping) return;
      stopping = true;
      terminal->stop();
    });
    return window;
  }

  void move() {
    auto *next = create_frame();
    next->SetTitle(frame->GetTitle());
    next->SetClientSize(frame->GetClientSize());
    // Keep the previous parent alive until the native move has succeeded.
    if (!panel->Reparent(next)) {
      next->Destroy();
      terminal->focus();
      return;
    }
    auto *old = frame;
    old->GetSizer()->Detach(panel);
    frame = next;
    SetTopWindow(frame);
    frame->GetSizer()->Add(panel, 1, wxEXPAND);
    terminal->moved();
    frame->Show();
    terminal->focus();
    old->Destroy();
  }

public:
  bool OnInit() override {
    frame = create_frame();
    // Native terminal controls own Tab and Return, including IME commits.
    panel = new wxPanel(frame, wxID_ANY, wxDefaultPosition, wxDefaultSize, 0);
    frame->GetSizer()->Add(panel, 1, wxEXPAND);
    frame->SetClientSize(800, 500);
    terminal = create_terminal_host(*panel, [this] {
      stopping = true;
      // The final I/O completion can still be using the host on its stack.
      CallAfter([this] {
        terminal.reset();
        frame->Destroy();
      });
    });
    if (!terminal) {
      frame->Destroy();
      return false;
    }
    frame->Show();
    terminal->focus();
    return true;
  }
};

}

wxIMPLEMENT_APP(elder_terms::TerminalApp);
