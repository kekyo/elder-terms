// elder-terms: A terminal application, inspired by personal computing in the 1990s.
// Copyright (c) Kouji Matsui. (@kekyo@mi.kekyo.net)
// Under MIT.
// https://github.com/kekyo/elder-terms/

#include "../src/wx-local-launcher.h"

#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <wx/app.h>
#include <wx/choice.h>
#include <wx/frame.h>
#include <wx/notebook.h>
#include <wx/stattext.h>
#include <wx/textctrl.h>

static wxNotebook *find_notebook(wxWindow *window) {
  if (auto *notebook = dynamic_cast<wxNotebook *>(window)) return notebook;
  for (auto *child : window->GetChildren())
    if (auto *found = find_notebook(child)) return found;
  return nullptr;
}

static wxWindow *find_label(wxWindow *window, const wxString &text) {
  if (auto *label = dynamic_cast<wxStaticText *>(window);
      label && label->GetLabel() == text) return label;
  for (auto *child : window->GetChildren())
    if (auto *found = find_label(child, text)) return found;
  return nullptr;
}

static wxWindow *find_control(wxWindow *window, const wxString &type) {
  if (type == "text" && dynamic_cast<wxTextCtrl *>(window)) return window;
  if (type == "choice" && dynamic_cast<wxChoice *>(window)) return window;
  for (auto *child : window->GetChildren())
    if (auto *found = find_control(child, type)) return found;
  return nullptr;
}

class LauncherSettingsTest final : public wxApp {
public:
  bool OnInit() override {
    const auto stamp = std::chrono::steady_clock::now().time_since_epoch().count();
    const auto root = std::filesystem::temp_directory_path() /
                      ("elder-terms-settings-layout-" + std::to_string(stamp));
    std::filesystem::create_directories(root / "connections");
    auto *launcher = elder_terms::create_local_launcher(root,
        [](const elder_terms::LocalShellConnectionSettings &) { return true; },
        [](const elder_terms::RemoteConnectionProfile &) { return true; });
    launcher->Show();
    launcher->SetClientSize(760, 440);
    auto *notebook = find_notebook(launcher);
    if (!notebook) std::exit(1);
    notebook->SetSelection(0);
    launcher->Layout();
    wxYield();
    auto *page = notebook->GetPage(0);
    auto *name_label = find_label(page, "Connection name");
    auto *kind_label = find_label(page, "Connection type");
    auto *name = find_control(page, "text");
    auto *kind = find_control(page, "choice");
    const bool aligned = name_label && kind_label && name && kind &&
        std::abs(name_label->GetScreenPosition().y - name->GetScreenPosition().y) < 12 &&
        std::abs(kind_label->GetScreenPosition().y - kind->GetScreenPosition().y) < 12 &&
        name->GetScreenPosition().x == kind->GetScreenPosition().x;
    launcher->Destroy();
    std::filesystem::remove_all(root);
    if (!aligned) std::fputs("General labels and controls are not aligned in rows\n", stderr);
    std::exit(aligned ? 0 : 1);
  }
};

wxIMPLEMENT_APP(LauncherSettingsTest);
