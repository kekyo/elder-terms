// elder-terms: A terminal application, inspired by personal computing in the 1990s.
// Copyright (c) Kouji Matsui. (@kekyo@mi.kekyo.net)
// Under MIT.
// https://github.com/kekyo/elder-terms/

#include "../../elder-terms/src/wx-local-launcher.h"

#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <wx/app.h>
#include <wx/button.h>
#include <wx/choice.h>
#include <wx/frame.h>

static wxChoice *find_connection_kind(wxWindow *window) {
  if (auto *choice = dynamic_cast<wxChoice *>(window)) return choice;
  for (auto *child : window->GetChildren()) {
    if (auto *found = find_connection_kind(child)) return found;
  }
  return nullptr;
}

class LauncherConnectTest final : public wxApp {
public:
  bool OnInit() override {
    const auto stamp = std::chrono::steady_clock::now().time_since_epoch().count();
    const auto root = std::filesystem::temp_directory_path() /
                      ("elder-terms-connect-enabled-" + std::to_string(stamp));
    std::filesystem::create_directories(root / "connections");
    auto *launcher = elder_terms::create_local_launcher(root,
        [](const elder_terms::SettingsStore &) { return true; },
        [](const elder_terms::RemoteConnectionProfile &) { return true; });
    auto *choice = find_connection_kind(launcher);
    auto *connect = dynamic_cast<wxButton *>(launcher->FindWindow(wxID_OPEN));
    if (!choice || !connect) {
      std::fputs("Launcher connection controls are missing\n", stderr);
      std::exit(1);
    }
    if (!choice->SetStringSelection("SSH")) std::exit(1);
    wxCommandEvent changed(wxEVT_CHOICE, choice->GetId());
    changed.SetEventObject(choice);
    choice->GetEventHandler()->ProcessEvent(changed);
    const bool enabled = connect->IsEnabled();
    launcher->Destroy();
    std::filesystem::remove_all(root);
    if (!enabled) std::fputs("New SSH connection cannot use Connect\n", stderr);
    std::exit(enabled ? 0 : 1);
  }
};

wxIMPLEMENT_APP(LauncherConnectTest);
