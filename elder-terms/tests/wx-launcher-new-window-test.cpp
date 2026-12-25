// elder-terms: A terminal application, inspired by personal computing in the 1990s.
// Copyright (c) Kouji Matsui. (@kekyo@mi.kekyo.net)
// Under MIT.
// https://github.com/kekyo/elder-terms/

#include "../src/wx-launcher-global.h"
#include "../src/wx-setting-controls.h"

#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <wx/app.h>
#include <wx/button.h>
#include <wx/choice.h>
#include <wx/textctrl.h>
#include <wx/timer.h>

static wxWindow *find_named(wxWindow *root, const wxString &name) {
  if (root->GetName() == name) return root;
  for (auto *child : root->GetChildren())
    if (auto *found = find_named(child, name)) return found;
  return nullptr;
}

class NewWindowTest final : public wxApp {
public:
  bool OnInit() override {
    const auto stamp = std::chrono::steady_clock::now().time_since_epoch().count();
    const auto root = std::filesystem::temp_directory_path() /
        ("elder-terms-wx-new-window-" + std::to_string(stamp));
    std::filesystem::create_directories(root / "connections");
    {
      std::ofstream(root / "connections" / "Alpha.ini") << "[general]\ntype=local\n";
      std::ofstream(root / "connections" / "Beta.ini") << "[general]\ntype=ssh\n";
    }
    elder_terms::WxLauncherGlobalDialog dialog(nullptr, root / "global.ini");
    auto *choice = dynamic_cast<wxChoice *>(find_named(&dialog, "new-window-connections"));
    auto *text = dynamic_cast<wxTextCtrl *>(find_named(&dialog, "global-general-new_window"));
    if (!choice || !text || choice->GetCount() != 3 ||
        choice->GetString(0) != elder_terms::wx_ui_text("None") ||
        choice->GetString(1) != "Alpha" || choice->GetString(2) != "Beta") {
      std::fputs("New Window must offer the saved connections\n", stderr);
      std::filesystem::remove_all(root);
      std::exit(1);
    }
    choice->SetSelection(2);
    wxCommandEvent changed(wxEVT_CHOICE, choice->GetId());
    changed.SetEventObject(choice);
    changed.SetInt(2);
    choice->GetEventHandler()->ProcessEvent(changed);
    if (text->GetValue() != "Beta") {
      std::fprintf(stderr, "Selecting a connection did not update New Window: '%s'\n",
                   text->GetValue().utf8_str().data());
      std::filesystem::remove_all(root);
      std::exit(1);
    }
    wxTimer timer(&dialog);
    dialog.Bind(wxEVT_TIMER, [&dialog](wxTimerEvent &) {
      wxCommandEvent save(wxEVT_BUTTON, wxID_SAVE);
      save.SetEventObject(dialog.FindWindow(wxID_SAVE));
      dialog.FindWindow(wxID_SAVE)->GetEventHandler()->ProcessEvent(save);
    }, timer.GetId());
    timer.StartOnce(100);
    const auto result = dialog.ShowModal();
    std::ifstream file(root / "global.ini");
    const std::string saved(std::istreambuf_iterator<char>(file), {});
    file.close();
    std::ofstream(root / "global.ini") << "[general]\nnew_window=Missing\n";
    elder_terms::WxLauncherGlobalDialog missing(nullptr, root / "global.ini");
    auto *missing_choice = dynamic_cast<wxChoice *>(
        find_named(&missing, "new-window-connections"));
    const bool unavailable = missing_choice && missing_choice->GetCount() == 4 &&
        missing_choice->GetStringSelection() ==
            "Missing (" + elder_terms::wx_ui_text("Unavailable") + ")";
    std::filesystem::remove_all(root);
    if (result != wxID_SAVE || saved.find("new_window=Beta") == std::string::npos ||
        !unavailable) {
      std::fputs("New Window selection was not saved\n", stderr);
      std::exit(1);
    }
    std::exit(0);
  }
};

wxIMPLEMENT_APP(NewWindowTest);
