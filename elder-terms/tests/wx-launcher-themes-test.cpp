// elder-terms: A terminal application, inspired by personal computing in the 1990s.
// Copyright (c) Kouji Matsui. (@kekyo@mi.kekyo.net)
// Under MIT.
// https://github.com/kekyo/elder-terms/

#include "../src/wx-launcher-global.h"
#include "../src/wx-setting-controls.h"
#include <elder-terms/application-version.h>

#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <gtk/gtk.h>
#include <wx/app.h>
#include <wx/button.h>
#include <wx/listbox.h>
#include <wx/notebook.h>
#include <wx/textctrl.h>
#include <wx/timer.h>

static wxWindow *find_named(wxWindow *root, const wxString &name) {
  if (root->GetName() == name) return root;
  for (auto *child : root->GetChildren())
    if (auto *found = find_named(child, name)) return found;
  return nullptr;
}

static wxNotebook *find_notebook(wxWindow *root) {
  if (auto *notebook = dynamic_cast<wxNotebook *>(root)) return notebook;
  for (auto *child : root->GetChildren())
    if (auto *found = find_notebook(child)) return found;
  return nullptr;
}

static void click(wxWindow *window) {
  wxCommandEvent event(wxEVT_BUTTON, window->GetId());
  event.SetEventObject(window);
  window->GetEventHandler()->ProcessEvent(event);
}

static void fail(const char *message) {
  std::fputs(message, stderr);
  std::exit(1);
}

struct ButtonAllocation {
  int minimum;
  bool undersized = false;
};

static void record_button_allocation(GtkWidget *, GtkAllocation *size, gpointer data) {
  auto &check = *static_cast<ButtonAllocation *>(data);
  if (size->width > 0 && size->width < check.minimum) check.undersized = true;
}

class ThemeTest final : public wxApp {
public:
  bool OnInit() override {
    const auto stamp = std::chrono::steady_clock::now().time_since_epoch().count();
    const auto root = std::filesystem::temp_directory_path() /
        ("elder-terms-wx-themes-" + std::to_string(stamp));
    std::filesystem::create_directories(root / "connections");
    {
      std::ofstream global(root / "global.ini");
      global << "[terminal]\nwidth=132\n";
      std::ofstream file(root / "theme.ini");
      file << "[theme.red]\nname=Red\n[theme.red.terminal]\nwidth=91\n";
      std::ofstream profile(root / "connections" / "Using.ini");
      profile << "[general]\ntype=local\ntheme=red\n";
    }
    elder_terms::WxLauncherGlobalDialog dialog(nullptr, root / "global.ini");
    auto *pages = find_notebook(&dialog);
    if (!pages || pages->GetPageCount() != 4 || pages->GetPageText(3) != "About")
      fail("Application settings do not expose the About page\n");
    pages->SetSelection(3);
    auto *info = find_named(&dialog, "application-information");
    if (!info || !info->GetLabel().Contains(wxString::FromUTF8(elder_terms::application_version())) ||
        !info->GetLabel().Contains("etctl: Unavailable") || !info->GetLabel().Contains("Global shortcuts"))
      fail("Missing version or desktop integration status\n");
    if (dialog.FindWindow(wxID_SAVE)->IsShown() || dialog.FindWindow(wxID_CANCEL)->GetLabel() != "Close")
      fail("Unedited About page should contain only the Close button\n");
    pages->SetSelection(2);
    auto *list = dynamic_cast<wxListBox *>(find_named(&dialog, "themes-list"));
    auto *name = dynamic_cast<wxTextCtrl *>(find_named(&dialog, "themes-name"));
    auto *add = find_named(&dialog, "themes-new");
    auto *duplicate = find_named(&dialog, "themes-duplicate");
    auto *remove = find_named(&dialog, "themes-delete");
    auto *width = dynamic_cast<wxTextCtrl *>(
        find_named(&dialog, "theme-terminal-width"));
    auto *theme_reset = dynamic_cast<wxButton *>(
        find_named(&dialog, "theme-default-terminal-width"));
    auto *global_width = dynamic_cast<wxTextCtrl *>(
        find_named(&dialog, "global-terminal-width"));
    auto *global_reset = dynamic_cast<wxButton *>(
        find_named(&dialog, "default-terminal-width"));
    if (!list || !name || !add || !duplicate || !remove || !width ||
        list->GetCount() != 1 || list->GetString(0) != "Red" ||
        width->GetValue() != "91")
      fail("Theme editor controls or saved values are missing\n");
    if (!theme_reset || !global_reset || !global_width ||
        theme_reset->GetLabel() != elder_terms::wx_ui_text("Reset") ||
        global_reset->GetLabel() != elder_terms::wx_ui_text("Reset") ||
        theme_reset->GetToolTipText() != elder_terms::wx_ui_text("Use global default") ||
        global_reset->GetToolTipText() != elder_terms::wx_ui_text("Use built-in default"))
      fail("Default reset controls do not match the GTK3 labels and targets\n");
    if (global_width->GetValue() != "132")
      fail("Global setting did not load before theme reset\n");
    auto *exterior = dynamic_cast<wxTextCtrl *>(find_named(&dialog, "theme-general-exterior_background"));
    auto *background = dynamic_cast<wxTextCtrl *>(find_named(&dialog, "theme-general-background"));
    auto *header = find_named(&dialog, "theme-preview-header");
    auto *body = find_named(&dialog, "theme-preview-body");
    auto *references = find_named(&dialog, "themes-references");
    if (!header || !body || !background || !exterior || !references ||
        references->GetLabel() != "Using")
      fail("Theme preview or reference display differs from GTK3\n");
    exterior->SetValue("#645321");
    background->SetValue("#010203");
    if (header->GetBackgroundColour() != wxColour(100, 83, 33) ||
        body->GetBackgroundColour() != wxColour(1, 2, 3)) fail("Preview does not follow theme edits\n");
    pages->SetSelection(3);
    if (!dialog.FindWindow(wxID_SAVE)->IsShown() || !dialog.FindWindow(wxID_SAVE)->IsEnabled())
      fail("Pending theme changes cannot be saved from About\n");
    pages->SetSelection(2);
    // A referenced theme is protected, while the new theme can be edited.
    if (remove->IsEnabled()) {
      fail("A referenced theme must not be deletable\n");
    }
    click(duplicate);
    if (list->GetCount() != 2 || name->GetValue() != "Red 2" ||
        width->GetValue() != "91" || !remove->IsEnabled())
      fail("Duplicate did not copy the selected theme\n");
    click(theme_reset);
    if (width->GetValue() != global_width->GetValue())
      fail("Theme reset did not restore the global value\n");
    global_width->SetValue("123");
    click(global_reset);
    if (global_width->GetValue() == "123" || global_width->GetValue() == "132")
      fail("Global reset did not restore the built-in value\n");
    name->SetValue("Copy");
    width->SetValue("101");
    click(add);
    if (list->GetCount() != 3) {
      fail("New theme did not appear in the list\n");
    }
    name->SetValue("Readable");
    width->SetValue("100");
    list->SetSelection(1);
    wxCommandEvent selected(wxEVT_LISTBOX, list->GetId());
    selected.SetEventObject(list);
    selected.SetInt(1);
    list->GetEventHandler()->ProcessEvent(selected);
    if (name->GetValue() != "Copy" || width->GetValue() != "101")
      fail("Theme edits were lost on selection change\n");
    click(remove);
    if (list->GetCount() != 2)
      fail("Unused theme could not be deleted\n");
    if (!pages || pages->GetPageText(0) != "Application" ||
        pages->GetPageText(1) != "Connection defaults" ||
        pages->GetPageText(2) != "Themes")
      fail("Application settings pages are out of order\n");
    wxTimer show_timer(&dialog);
    wxTimer save_timer(&dialog);
    ButtonAllocation new_button_allocation{add->GetBestSize().x};
    g_signal_connect(add->GetHandle(), "size-allocate", G_CALLBACK(record_button_allocation),
                     &new_button_allocation);
    dialog.Bind(wxEVT_TIMER, [pages, add, &new_button_allocation](wxTimerEvent &) {
      pages->SetSelection(2);
      if (new_button_allocation.undersized || add->GetSize().x < add->GetBestSize().x)
        fail("New theme button was allocated less than its content width\n");
    }, show_timer.GetId());
    dialog.Bind(wxEVT_TIMER, [&dialog](wxTimerEvent &) {
      click(dialog.FindWindow(wxID_SAVE));
    }, save_timer.GetId());
    show_timer.StartOnce(100);
    save_timer.StartOnce(200);
    const auto result = dialog.ShowModal();
    std::ifstream file(root / "theme.ini");
    const std::string saved(std::istreambuf_iterator<char>(file), {});
    const bool valid = result == wxID_SAVE &&
        saved.find("name=Readable") != std::string::npos &&
        saved.find("width=100") != std::string::npos;
    std::filesystem::remove_all(root);
    if (!valid) fail("Theme edit was not saved\n");
    std::exit(0);
  }
};

wxIMPLEMENT_APP(ThemeTest);
