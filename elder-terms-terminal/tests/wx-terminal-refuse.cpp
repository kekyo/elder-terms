// elder-terms: A terminal application, inspired by personal computing in the 1990s.
// Copyright (c) Kouji Matsui. (@kekyo@mi.kekyo.net)
// Under MIT.
// https://github.com/kekyo/elder-terms/

#include "../src/wx/terminal-host.h"

#include <wx/frame.h>
#include <wx/textctrl.h>

namespace elder_terms {

// The native control rejects the new frame after wx has changed the parent.
class RefusingHost final : public TerminalHost {
  wxTextCtrl *input;
  wxWindow *original;
  std::function<void()> closed;
  bool refused = false;

public:
  RefusingHost(wxWindow &panel, std::function<void()> on_close)
      : input(new wxTextCtrl(&panel, wxID_ANY)),
        original(wxGetTopLevelParent(&panel)), closed(std::move(on_close)) {
    input->Bind(wxEVT_TEXT, [this](wxCommandEvent &) {
      wxGetTopLevelParent(input)->SetLabel(input->GetValue());
    });
  }

  void focus() override {
    input->SetFocus();
    wxGetTopLevelParent(input)->SetLabel(refused ? "probe-refused" : "probe-ready");
  }

  bool moved() override {
    if (wxGetTopLevelParent(input) == original) return true;
    refused = true;
    return false;
  }

  void stop() override { closed(); }
  void copy() override {}
  void paste() override {}
};

std::unique_ptr<TerminalHost> create_terminal_host(
    wxWindow &parent, const LocalShellConnectionSettings &, std::function<void()> closed) {
  return std::make_unique<RefusingHost>(parent, std::move(closed));
}

}
