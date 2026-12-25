// elder-terms: A terminal application, inspired by personal computing in the 1990s.
// Copyright (c) Kouji Matsui. (@kekyo@mi.kekyo.net)
// Under MIT.
// https://github.com/kekyo/elder-terms/

#include "../src/wx-local-launcher.h"
#include <elder-terms/settings.h>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <wx/app.h>
#include <wx/button.h>
#include <wx/choice.h>
#include <wx/clrpicker.h>
#include <wx/frame.h>
#include <wx/textctrl.h>

class SettingControlsTest final : public wxApp {
public:
  bool OnInit() override {
    const auto stamp = std::chrono::steady_clock::now().time_since_epoch().count();
    const auto root = std::filesystem::temp_directory_path() /
                      ("elder-terms-settings-choices-" + std::to_string(stamp));
    std::filesystem::create_directories(root / "connections");
    const auto path = root / "connections" / "Local.ini";
    std::ofstream(path) << "[general]\ntype=local\n";
    std::ofstream(root / "global.ini") << "[terminal]\nwidth=97\n";
    int opened = 0;
    auto *launcher = elder_terms::create_local_launcher(root,
        [&](const elder_terms::SettingsStore &) { ++opened; return true; },
        [](const elder_terms::RemoteConnectionProfile &) { return false; });
    const auto find = [launcher](const wxString &id) {
      return wxWindow::FindWindowByName("setting-" + id, launcher);
    };
    const auto action = [launcher](int id) {
      wxCommandEvent event(wxEVT_MENU, id);
      launcher->GetEventHandler()->ProcessEvent(event);
    };
    bool passed = true;
    const auto check = [&](bool result, const char *message) {
      if (result) return;
      std::fprintf(stderr, "%s\n", message);
      passed = false;
    };
    auto *color = dynamic_cast<wxColourPickerCtrl *>(find("general-exterior_background-color"));
    auto *effect = dynamic_cast<wxChoice *>(find("general-receive_effect-choice"));
    check(color && effect && effect->GetCount() == 4, "Missing color or receive effect selector");
    check(find("terminal-background_image-browse") && find("terminal-bell_sound-browse") &&
          find("http-ca_file-browse") && find("ftp-ca_file-browse") &&
          find("webdav-ca_file-browse"), "Missing file selection");
    check(wxWindow::FindWindowByLabel("Titlebar receive effect", launcher) &&
          wxWindow::FindWindowByLabel("Character encoding", launcher), "Setting names differ");
    auto *connection_icon = find("general-icon");
    auto *theme = wxWindow::FindWindowByName("connection-theme", launcher);
    auto *kind = wxWindow::FindWindowByName("connection-kind", launcher);
    launcher->Layout();
    wxYield();
    check(connection_icon && theme && kind &&
          connection_icon->GetPosition().y < theme->GetPosition().y &&
          theme->GetPosition().y < kind->GetPosition().y, "General page order differs");
    check(kind && kind->GetRect().GetRight() <= kind->GetParent()->GetClientSize().x,
          "General fields exceed the notebook width");
    auto *width = dynamic_cast<wxTextCtrl *>(find("terminal-width"));
    check(width && width->GetToolTipText().Contains("global default"), "Missing inheritance source");
    if (color && effect) {
      const wxColour tint(0x12, 0x34, 0x56);
      color->SetColour(tint);
      wxColourPickerEvent pick(color, color->GetId(), tint);
      color->GetEventHandler()->ProcessEvent(pick);
      effect->SetSelection(3);
      wxCommandEvent select(wxEVT_CHOICE, effect->GetId());
      select.SetEventObject(effect);
      effect->GetEventHandler()->ProcessEvent(select);
      action(wxID_SAVE);
      std::ifstream saved(path);
      const std::string content(std::istreambuf_iterator<char>(saved), {});
      check(content.find("exterior_background=#123456") != std::string::npos &&
            content.find("receive_effect=strong") != std::string::npos &&
            color->GetColour() == tint, "Picker selection was not persisted");
    }
    auto *zoom_out = dynamic_cast<wxTextCtrl *>(find("terminal-zoom_out_key"));
    if (!zoom_out) std::exit(1);
    zoom_out->SetValue("ctrl+equal");
    check(!launcher->FindWindow(wxID_OPEN)->IsEnabled() &&
          !launcher->FindWindow(wxID_SAVE)->IsEnabled(), "Duplicate shortcuts were accepted");
    action(wxID_OPEN);
    check(opened == 0, "Keyboard launch ignored duplicate shortcuts");
    zoom_out->SetValue("ctrl+minus");
    action(wxID_SAVE);
    action(wxID_OPEN);
    check(opened == 1, "Repaired settings could not launch");
    std::ofstream(root / "global.ini") << "[terminal]\nwidth=99\n";
    action(wxID_OPEN);
    check(opened == 1, "Launch used stale inherited settings");
    launcher->Destroy();
    std::filesystem::remove_all(root);
    std::exit(passed ? 0 : 1);
  }
};

wxIMPLEMENT_APP(SettingControlsTest);
