// elder-terms: A terminal application, inspired by personal computing in the 1990s.
// Copyright (c) Kouji Matsui. (@kekyo@mi.kekyo.net)
// Under MIT.
// https://github.com/kekyo/elder-terms/

#include "../../src/file-transfer/wx-transfer-window.h"
#include "../../../elder-terms-terminal/src/wx/terminal-caption.h"
#include "../../../elder-terms-terminal/src/wx/terminal-dispatcher.h"

#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <wx/app.h>
#include <wx/button.h>
#include <wx/frame.h>
#include <wx/listctrl.h>
#include <wx/timer.h>
#include <wx/utils.h>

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

class RefreshTest final : public wxApp {
  std::filesystem::path directory;
  wxTimer deadline{this};
  int connection_attempts = 0;
  std::shared_ptr<elder_terms::TerminalDispatcher> dispatcher;

public:
  bool OnInit() override {
    dispatcher = elder_terms::terminal_dispatcher();
    directory = std::filesystem::temp_directory_path() /
        ("wx-transfer-refresh-" + std::to_string(wxGetProcessId()));
    std::filesystem::create_directories(directory);
    std::ofstream(directory / "local-only.txt") << "contents";
    elder_terms::WxTransferWindow *slot = nullptr;
    elder_terms::TransferWindowOptions options;
    options.local_directory = directory.string();
    elder_terms::show_transfer_window(slot, "FTP",
        [this](cardio::cancellation) -> cardio::promise<std::shared_ptr<elder_terms::RemoteFileClient>> {
          ++connection_attempts;
          co_return {};
        }, std::move(options));
    wxFrame *window = nullptr;
    for (auto *candidate : wxTopLevelWindows)
      if (auto *frame = dynamic_cast<wxFrame *>(candidate);
          frame && frame->GetTitle() == "FTP") window = frame;
    require(window, "Transfer window did not open");
    auto *local = dynamic_cast<wxListCtrl *>(find_named(window, "transfer-local-files"));
    auto *refresh = dynamic_cast<wxButton *>(find_named(window, "transfer-local-refresh"));
    require(local && refresh, "Local Refresh control is missing");
    local->Bind(wxEVT_LIST_INSERT_ITEM, [this, local](wxListEvent &) {
      require(local->GetItemText(0) == "local-only.txt", "Local directory was not refreshed");
      require(connection_attempts == 1, "Local Refresh attempted a remote connection");
      std::filesystem::remove_all(directory);
      std::exit(0);
    });
    Bind(wxEVT_TIMER, [this](wxTimerEvent &) {
      std::fprintf(stderr, "connection attempts: %d\n", connection_attempts);
      std::filesystem::remove_all(directory);
      require(false, "Local Refresh did not complete");
    });
    deadline.StartOnce(5000);
    Bind(wxEVT_IDLE, [refresh, sent = false](wxIdleEvent &idle) mutable {
      if (sent) return;
      if (!refresh->IsEnabled()) {
        idle.RequestMore();
        return;
      }
      sent = true;
      wxCommandEvent click(wxEVT_BUTTON, refresh->GetId());
      refresh->GetEventHandler()->ProcessEvent(click);
    });
    return true;
  }
};

wxIMPLEMENT_APP(RefreshTest);
