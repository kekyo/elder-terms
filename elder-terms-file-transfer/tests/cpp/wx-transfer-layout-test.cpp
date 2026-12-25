// elder-terms: A terminal application, inspired by personal computing in the 1990s.
// Copyright (c) Kouji Matsui. (@kekyo@mi.kekyo.net)
// Under MIT.
// https://github.com/kekyo/elder-terms/

#include "../../src/file-transfer/wx-transfer-window.h"
#include "../../../elder-terms-terminal/src/wx/terminal-caption.h"

#include <cstdio>
#include <cstdlib>
#include <wx/app.h>
#include <wx/button.h>
#include <wx/frame.h>
#include <wx/listctrl.h>
#include <wx/menu.h>
#include <wx/splitter.h>

namespace elder_terms {
void request_terminal_menu(wxFrame &, TerminalMenu) {}
}

static wxWindow *find_named(wxWindow *root, const wxString &name) {
  if (root->GetName() == name) return root;
  for (auto *child : root->GetChildren())
    if (auto *found = find_named(child, name)) return found;
  return nullptr;
}

static void require(bool ok, const char *message) {
  if (!ok) { std::fprintf(stderr, "%s\n", message); std::exit(1); }
}

class LayoutTest final : public wxApp {
public:
  bool OnInit() override {
    elder_terms::WxTransferWindow *slot = nullptr;
    elder_terms::show_transfer_window(slot, "FTP",
        [](cardio::cancellation) -> cardio::promise<std::shared_ptr<elder_terms::RemoteFileClient>> {
          co_return {};
        });
    wxFrame *window = nullptr;
    for (auto *candidate : wxTopLevelWindows)
      if (auto *frame = dynamic_cast<wxFrame *>(candidate);
          frame && frame->GetTitle() == "FTP") window = frame;
    require(window, "Transfer window did not open");
    auto *sides = dynamic_cast<wxSplitterWindow *>(find_named(window, "transfer-sides"));
    auto *history = dynamic_cast<wxSplitterWindow *>(find_named(window, "transfer-history-split"));
    auto *local = dynamic_cast<wxListCtrl *>(find_named(window, "transfer-local-files"));
    auto *remote = dynamic_cast<wxListCtrl *>(find_named(window, "transfer-remote-files"));
    require(sides && history && sides->IsSplit() && history->IsSplit(),
        "File panes and history must have movable boundaries");
    require(local && remote && local->GetColumnCount() == 3 && remote->GetColumnCount() == 3 &&
        !(local->GetWindowStyle() & wxLC_SINGLE_SEL) &&
        !(remote->GetWindowStyle() & wxLC_SINGLE_SEL),
        "Both file lists must show three columns and allow multiple selections");
    require(find_named(window, "transfer-local-refresh") &&
        find_named(window, "transfer-remote-refresh"),
        "Both file panes need their own Refresh action");
    auto *jobs = dynamic_cast<wxListCtrl *>(find_named(window, "transfer-history-jobs"));
    require(jobs && jobs->GetColumnCount() == 11 &&
        find_named(window, "transfer-history-details") &&
        find_named(window, "transfer-history-cancel") &&
        find_named(window, "transfer-history-retry"),
        "Transfer history must show job outcomes, details, cancel and retry");
    require(window->GetMenuBar() && window->GetMenuBar()->FindMenu("Application") != wxNOT_FOUND &&
        window->GetMenuBar()->FindMenuItem("Application", "About elder-terms") == wxID_ABOUT,
        "File window needs an Application menu with About");
    std::exit(0);
  }
};

wxIMPLEMENT_APP(LayoutTest);
