// elder-terms: A terminal application, inspired by personal computing in the 1990s.
// Copyright (c) Kouji Matsui. (@kekyo@mi.kekyo.net)
// Under MIT.
// https://github.com/kekyo/elder-terms/

#include "../src/wx-local-launcher.h"
#include "../src/wx-launcher-global.h"

#include <elder-terms/settings.h>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <wx/app.h>
#include <wx/button.h>
#include <wx/choice.h>
#include <wx/frame.h>
#include <wx/listbox.h>
#include <wx/menu.h>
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

static wxWindow *find_named(wxWindow *window, const wxString &name) {
  if (window->GetName() == name) return window;
  for (auto *child : window->GetChildren())
    if (auto *found = find_named(child, name)) return found;
  return nullptr;
}

static bool has_page(wxNotebook *notebook, const wxString &label) {
  for (std::size_t index = 0; index < notebook->GetPageCount(); ++index)
    if (notebook->GetPageText(index) == label) return true;
  return false;
}

class LauncherSettingsTest final : public wxApp {
public:
  bool OnInit() override {
    const auto stamp = std::chrono::steady_clock::now().time_since_epoch().count();
    const auto root = std::filesystem::temp_directory_path() /
                      ("elder-terms-settings-layout-" + std::to_string(stamp));
    std::filesystem::create_directories(root / "connections");
    {
      std::ofstream global(root / "global.ini");
      global << "[terminal]\nwidth=132\n";
      std::ofstream themes(root / "theme.ini");
      themes << "[theme.readable]\nname=Readable\n[theme.readable.terminal]\nwidth=69\n";
      std::ofstream local(root / "connections" / "Local.ini");
      local << "[general]\ntype=local\n[local]\ncommand_line=/bin/sh\n";
      local << "[macro.reply]\nregex=^hello$\nsend=world\n"
               "[macro.later]\nregex=^later$\nsend=later\n"
               "[hyperlink]\nenabled=true\n"
               "[hyperlink.example]\nsource=terminal-text\nregex=^example$\n"
               "command=xdg-open\narguments=${0};\n"
               "[hyperlink.later]\nsource=osc8\nregex=^later$\ncommand=xdg-open\n";
    }
    auto *launcher = elder_terms::create_local_launcher(root,
        [](const elder_terms::SettingsStore &) { return true; },
        [](const elder_terms::RemoteConnectionProfile &) { return true; });
    launcher->Show();
    launcher->SetClientSize(760, 440);
    auto *notebook = find_notebook(launcher);
    if (!notebook) std::exit(1);
    const auto select_page = [&](const wxString &label) {
      const auto id = launcher->GetMenuBar()->FindMenuItem("Connections", label);
      if (id == wxNOT_FOUND) return false;
      wxCommandEvent event(wxEVT_MENU, id);
      launcher->GetEventHandler()->ProcessEvent(event);
      return notebook->GetPageText(notebook->GetSelection()) == label;
    };
    const bool macro_page = select_page("Macro");
    wxYield();
    auto *send = find_named(notebook, "macro-send-text");
    if (!macro_page || !send || send->GetSize().y < launcher->FromDIP(60)) {
      std::fputs("The selected macro must have a usable multiline input\n", stderr);
      std::exit(1);
    }
    const bool navigation = select_page("Links") &&
        launcher->GetMenuBar()->FindMenuItem("Connections", "Application settings") == wxID_PREFERENCES;
    if (!navigation) std::fputs("Cannot navigate to the shared editors from Connections\n", stderr);
    wxYield();
    auto *link_id = dynamic_cast<wxTextCtrl *>(find_named(notebook, "hyperlink-rule-id"));
    auto *links = find_named(notebook, "hyperlink-rule-list");
    auto *fonts = dynamic_cast<wxTextCtrl *>(find_named(notebook, "setting-terminal-font_families"));
    const bool usable_editors = links && link_id && link_id->GetValue() == "example" &&
        links->GetSize().x >= notebook->GetClientSize().x - launcher->FromDIP(60) &&
        fonts && fonts->IsMultiLine();
    if (!usable_editors) std::fputs("Link rule should use the full page and multi-value fields need multiple lines\n", stderr);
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
    const bool connection_pages = has_page(notebook, "Local") &&
        !has_page(notebook, "SSH") && !has_page(notebook, "TELNET") &&
        !has_page(notebook, "Serial") && !has_page(notebook, "FTP") &&
        !has_page(notebook, "SFTP") && !has_page(notebook, "HTTP/HTTPS") &&
        !has_page(notebook, "WebDAV") && !has_page(notebook, "NFS") &&
        !has_page(notebook, "SMB") && !has_page(notebook, "SSH proxy");
    const bool common_pages = has_page(notebook, "Terminal") &&
        has_page(notebook, "Terminal appearance") && has_page(notebook, "Transfer") &&
        has_page(notebook, "Logging") && has_page(notebook, "Macro") &&
        has_page(notebook, "Links") &&
        find_named(notebook, "setting-terminal-width") &&
        find_named(notebook, "setting-transfer-base_path");
    auto *width = dynamic_cast<wxTextCtrl *>(
        find_named(notebook, "setting-terminal-width"));
    auto *inherit = dynamic_cast<wxButton *>(
        find_named(notebook, "inherit-terminal-width"));
    const bool inherited = width && width->GetValue() == "132";
    auto *launch = launcher->FindWindow(wxID_OPEN);
    auto *save_connection = launcher->FindWindow(wxID_SAVE);
    int terminal_page = wxNOT_FOUND;
    for (std::size_t i = 0; i < notebook->GetPageCount(); ++i)
      if (notebook->GetPageText(i) == "Terminal") terminal_page = static_cast<int>(i);
    if (save_connection->IsEnabled() || !launch->IsEnabled()) {
      std::fputs("An unchanged profile should only offer launch\n", stderr);
      std::exit(1);
    }
    width->SetValue("no number");
    if (terminal_page == wxNOT_FOUND || notebook->GetPageImage(terminal_page) == wxNOT_FOUND) {
      std::fputs("An invalid width should identify the Terminal tab\n", stderr);
      std::exit(1);
    }
    if (launch->IsEnabled() || save_connection->IsEnabled()) {
      std::fputs("An invalid terminal width must prevent launch and save while editing\n", stderr);
      std::exit(1);
    }
    width->SetValue("120");
    if (!launch->IsEnabled() || !save_connection->IsEnabled() ||
        notebook->GetPageImage(terminal_page) != wxNOT_FOUND) {
      std::fputs("Correcting the width must restore both actions\n", stderr);
      std::exit(1);
    }
    wxCommandEvent save(wxEVT_BUTTON, wxID_SAVE);
    save.SetEventObject(launcher);
    launcher->GetEventHandler()->ProcessEvent(save);
    std::ifstream saved(root / "connections" / "Local.ini");
    const std::string contents(std::istreambuf_iterator<char>(saved), {});
    if (!width->GetToolTipText().Contains("132") || width->GetToolTipText().Contains("120")) {
      std::fputs("An overridden value must still describe its inherited width\n", stderr);
      std::exit(1);
    }
    const bool persisted = contents.find("width=120") != std::string::npos;
    if (inherit) {
      wxCommandEvent reset(wxEVT_BUTTON, inherit->GetId());
      reset.SetEventObject(inherit);
      inherit->GetEventHandler()->ProcessEvent(reset);
      launcher->GetEventHandler()->ProcessEvent(save);
    }
    std::ifstream restored(root / "connections" / "Local.ini");
    const std::string restored_contents(std::istreambuf_iterator<char>(restored), {});
    const bool reset_to_global = width && width->GetValue() == "132" &&
        restored_contents.find("width=") == std::string::npos;
    auto *theme = dynamic_cast<wxChoice *>(find_named(notebook, "connection-theme"));
    if (theme && theme->GetCount() == 2) {
      theme->SetSelection(1);
      wxCommandEvent select(wxEVT_CHOICE, theme->GetId());
      select.SetEventObject(theme);
      theme->GetEventHandler()->ProcessEvent(select);
      launcher->GetEventHandler()->ProcessEvent(save);
    }
    std::ifstream themed(root / "connections" / "Local.ini");
    const std::string themed_contents(std::istreambuf_iterator<char>(themed), {});
    const bool theme_saved = theme && theme->GetStringSelection() == "Readable" &&
        width && width->GetValue() == "69" && themed_contents.find("theme=readable") != std::string::npos &&
        themed_contents.find("width=") == std::string::npos;
    auto *macro_list = dynamic_cast<wxListBox *>(find_named(notebook, "macro-rule-list"));
    auto *link_list = dynamic_cast<wxListBox *>(find_named(notebook, "hyperlink-rule-list"));
    auto *macro_id = dynamic_cast<wxTextCtrl *>(find_named(notebook, "macro-rule-id"));
    const bool rules_loaded = macro_list && link_list && macro_list->GetCount() == 2 &&
        link_list->GetCount() == 2 && macro_list->GetString(0) == "reply" &&
        link_list->GetString(0) == "example";
    if (macro_list && macro_id) {
      macro_list->SetSelection(0);
      wxCommandEvent selected(wxEVT_LISTBOX, macro_list->GetId());
      selected.SetEventObject(macro_list);
      macro_list->GetEventHandler()->ProcessEvent(selected);
      macro_id->SetValue("later");
      if (launch->IsEnabled() || save_connection->IsEnabled()) {
        std::fputs("Duplicate macro IDs must prevent launch and save\n", stderr);
        std::exit(1);
      }
      macro_id->SetValue("renamed");
      launcher->GetEventHandler()->ProcessEvent(save);
    }
    std::ifstream rules_file(root / "connections" / "Local.ini");
    const std::string rule_contents(std::istreambuf_iterator<char>(rules_file), {});
    const bool rule_saved = rule_contents.find("[macro.renamed]") != std::string::npos &&
        rule_contents.find("[macro.reply]") == std::string::npos &&
        rule_contents.find("[hyperlink.example]") != std::string::npos;
    auto *macro_down = dynamic_cast<wxButton *>(find_named(notebook, "macro-move-down"));
    auto *link_down = dynamic_cast<wxButton *>(find_named(notebook, "hyperlink-move-down"));
    if (macro_list && macro_down) {
      macro_list->SetSelection(0);
      wxCommandEvent selected(wxEVT_LISTBOX, macro_list->GetId());
      selected.SetEventObject(macro_list);
      macro_list->GetEventHandler()->ProcessEvent(selected);
      wxCommandEvent move(wxEVT_BUTTON, macro_down->GetId());
      move.SetEventObject(macro_down);
      macro_down->GetEventHandler()->ProcessEvent(move);
    }
    if (link_list && link_down) {
      link_list->SetSelection(0);
      wxCommandEvent selected(wxEVT_LISTBOX, link_list->GetId());
      selected.SetEventObject(link_list);
      link_list->GetEventHandler()->ProcessEvent(selected);
      wxCommandEvent move(wxEVT_BUTTON, link_down->GetId());
      move.SetEventObject(link_down);
      link_down->GetEventHandler()->ProcessEvent(move);
    }
    const bool priorities_changed = macro_list && link_list &&
        macro_list->GetString(0) == "later" &&
        macro_list->GetString(1) == "renamed" &&
        link_list->GetString(0) == "later" &&
        link_list->GetString(1) == "example";
    if (priorities_changed) launcher->GetEventHandler()->ProcessEvent(save);
    std::ifstream ordered_file(root / "connections" / "Local.ini");
    const std::string ordered_contents(std::istreambuf_iterator<char>(ordered_file), {});
    const bool priorities_saved = priorities_changed &&
        ordered_contents.find("[macro.later]") < ordered_contents.find("[macro.renamed]") &&
        ordered_contents.find("[hyperlink.later]") < ordered_contents.find("[hyperlink.example]");
    elder_terms::WxLauncherGlobalDialog global_dialog(launcher, root / "global.ini");
    auto *categories = dynamic_cast<wxChoice *>(find_named(&global_dialog, "default-categories"));
    const wxString expected[] = {"General", "Local", "TELNET", "Serial", "SSH", "SFTP", "FTP",
        "WebDAV", "HTTP/HTTPS", "SMB", "NFS", "SSH proxy", "Terminal", "Terminal appearance",
        "Transfer", "Logging", "Links"};
    if (!categories || categories->GetCount() != std::size(expected)) {
      std::fputs("The connection defaults must expose all 17 categories\n", stderr);
      std::exit(1);
    }
    for (unsigned int i = 0; i < std::size(expected); ++i) {
      if (categories->GetString(i) != expected[i]) std::exit(1);
    }
    auto *global_width = dynamic_cast<wxTextCtrl *>(
        find_named(&global_dialog, "global-terminal-width"));
    auto *apply = global_dialog.FindWindow(wxID_SAVE);
    global_width->SetValue("abc");
    if (apply->IsEnabled()) {
      std::fputs("An invalid default width must disable Save\n", stderr);
      std::exit(1);
    }
    auto *reset_width = find_named(&global_dialog, "default-terminal-width");
    if (!reset_width) {
      std::fputs("The default width must have a reset action\n", stderr);
      std::exit(1);
    }
    wxCommandEvent reset_default(wxEVT_BUTTON, reset_width->GetId());
    reset_default.SetEventObject(reset_width);
    reset_width->GetEventHandler()->ProcessEvent(reset_default);
    if (!apply->IsEnabled() || global_width->GetValue() == "abc") {
      std::fputs("Reset must immediately clear the default's validation error\n", stderr);
      std::exit(1);
    }
    auto *min_tls = dynamic_cast<wxTextCtrl *>(find_named(&global_dialog, "global-ftp-tls_min_version"));
    auto *max_tls = dynamic_cast<wxTextCtrl *>(find_named(&global_dialog, "global-ftp-tls_max_version"));
    min_tls->SetValue("1.3");
    max_tls->SetValue("1.2");
    if (apply->IsEnabled()) {
      std::fputs("Contradictory FTP TLS bounds must disable Save\n", stderr);
      std::exit(1);
    }
    max_tls->SetValue("default");
    if (!apply->IsEnabled()) {
      std::fputs("Corrected FTP TLS bounds should enable Save\n", stderr);
      std::exit(1);
    }
    for (const auto *transport : {"ssh", "telnet", "ftp", "webdav", "smb", "nfs"}) {
      if (!find_named(launcher, wxString("choose-address-") + transport)) {
        std::fprintf(stderr, "Cannot choose a discovered address for %s\n", transport);
        std::exit(1);
      }
    }
    bool complete = true;
    const auto defaults = elder_terms::create_default_settings(
        elder_terms::default_terminal_display_settings(14), "Local");
    for (const auto &entry : defaults.entries) {
      const auto &key = entry.definition.key;
      // Connection identity and theme are edited by the General page.
      if (key.section == "general" && (key.name == "name" || key.name == "type" ||
          key.name == "connection_id" || key.name == "theme")) continue;
      const auto id = key.section + "-" + key.name;
      const auto control = id == "serial-device" ? id : "setting-" + id;
      if (!find_named(notebook, wxString::FromUTF8(control))) {
        std::fprintf(stderr, "Missing connection field %s\n", id.c_str());
        complete = false;
      }
      if (elder_terms::setting_is_inheritable(key) &&
          !find_named(&global_dialog, wxString::FromUTF8("global-" + id))) {
        std::fprintf(stderr, "Missing global default %s\n", id.c_str());
        complete = false;
      }
    }
    auto *default_port = dynamic_cast<wxTextCtrl *>(find_named(&global_dialog, "global-ssh-port"));
    CallAfter([&global_dialog, global_width, default_port] {
      if (default_port) default_port->SetValue("2222");
      if (global_width) global_width->SetValue("101");
      auto *save_button = global_dialog.FindWindow(wxID_SAVE);
      wxCommandEvent save_global(wxEVT_BUTTON, wxID_SAVE);
      save_global.SetEventObject(save_button);
      save_button->GetEventHandler()->ProcessEvent(save_global);
    });
    const auto global_result = global_dialog.ShowModal();
    std::ifstream global_file(root / "global.ini");
    const std::string global_contents(std::istreambuf_iterator<char>(global_file), {});
    const bool global_saved = global_width && default_port &&
        global_contents.find("port=2222") != std::string::npos && global_result == wxID_SAVE &&
        global_contents.find("width=101") != std::string::npos;
    launcher->Destroy();
    std::filesystem::remove_all(root);
    if (!aligned) std::fputs("General labels and controls are not aligned in rows\n", stderr);
    if (!common_pages || !connection_pages)
      std::fputs("Relevant settings tabs or controls are missing\n", stderr);
    if (!theme_saved || !inherited || !persisted || !reset_to_global)
      std::fputs("Shared setting inheritance or save failed\n", stderr);
    if (!rules_loaded || !rule_saved)
      std::fputs("Macro or hyperlink rule edit failed\n", stderr);
    if (!priorities_saved)
      std::fputs("Macro or hyperlink priority move failed\n", stderr);
    if (!global_saved) std::fputs("Application settings edit failed\n", stderr);
    std::exit(complete && navigation && usable_editors && aligned && common_pages && connection_pages && inherited &&
              persisted && reset_to_global && theme_saved && rules_loaded && rule_saved &&
              priorities_saved &&
              global_saved ? 0 : 1);
  }
};

wxIMPLEMENT_APP(LauncherSettingsTest);
