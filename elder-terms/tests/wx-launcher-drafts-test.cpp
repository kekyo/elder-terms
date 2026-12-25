// elder-terms: A terminal application, inspired by personal computing in the 1990s.
// Copyright (c) Kouji Matsui. (@kekyo@mi.kekyo.net)
// Under MIT.
// https://github.com/kekyo/elder-terms/

#include "../src/wx-local-launcher.h"
#include "../../elder-terms-terminal/src/wx/terminal-host.h"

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
#include "../src/wx-connection-list.h"
#include <wx/notebook.h>
#include <wx/textctrl.h>

static wxNotebook *find_notebook(wxWindow *window) {
  if (auto *notebook = dynamic_cast<wxNotebook *>(window)) return notebook;
  for (auto *child : window->GetChildren())
    if (auto *found = find_notebook(child)) return found;
  return nullptr;
}

static bool has_page(wxNotebook *notebook, const wxString &label) {
  for (std::size_t index = 0; index < notebook->GetPageCount(); ++index)
    if (notebook->GetPageText(index) == label) return true;
  return false;
}

class LauncherDraftsTest final : public wxApp {
public:
  bool OnInit() override {
    const auto stamp = std::chrono::steady_clock::now().time_since_epoch().count();
    const auto root = std::filesystem::temp_directory_path() /
                      ("elder-terms-launcher-drafts-" + std::to_string(stamp));
    std::filesystem::create_directories(root / "connections");
    const auto profile = root / "connections" / "Local.ini";
    std::ofstream(profile) << "[general]\ntype=local\n[local]\ncommand_line=/bin/sh\n";
    std::shared_ptr<const elder_terms::SettingsStore> attempt;
    auto *launcher = elder_terms::create_local_launcher(root,
        [](const elder_terms::SettingsStore &) { return true; },
        [&](const elder_terms::RemoteConnectionProfile &remote) {
          attempt = remote.draft;
          return false;
        });
    auto *notebook = find_notebook(launcher);
    if (!notebook) std::exit(1);
    auto *selector = dynamic_cast<wxChoice *>(launcher->FindWindowByName("connection-kind", launcher));
    const auto change_type = [&](const wxString &value) {
      if (!selector || !selector->IsEnabled() || !selector->SetStringSelection(value)) return false;
      wxCommandEvent changed(wxEVT_CHOICE, selector->GetId());
      changed.SetEventObject(selector);
      selector->GetEventHandler()->ProcessEvent(changed);
      return true;
    };
    const auto action = [&](int id) {
      wxCommandEvent event(wxEVT_MENU, id);
      launcher->GetEventHandler()->ProcessEvent(event);
    };
    auto *address = dynamic_cast<wxTextCtrl *>(launcher->FindWindowByName("setting-ssh-address", launcher));
    auto *user = dynamic_cast<wxTextCtrl *>(launcher->FindWindowByName("setting-ssh-username", launcher));
    auto *command = dynamic_cast<wxTextCtrl *>(launcher->FindWindowByName("setting-local-command_line", launcher));
    if (!selector || !address || !user || !command) std::exit(1);
    std::ofstream(root / "global.ini") << "\n[general]\ntype=ssh\n";
    action(wxID_REFRESH);
    const wxString expected[] = {"Local shell", "TELNET", "Serial", "SSH", "SFTP",
        "FTP", "WebDAV", "HTTP/HTTPS", "SMB", "NFS"};
    for (unsigned int i = 0; i < std::size(expected); ++i) {
      if (selector->GetString(i) != expected[i]) {
        std::fprintf(stderr, "Expected %s at connection type %u\n", expected[i].utf8_string().c_str(), i);
        std::exit(1);
      }
    }
    const bool global_kind = notebook->IsEnabled() && selector->GetStringSelection() == "Local shell";
    if (!global_kind) std::fputs("Global SSH default disabled a local connection\n", stderr);
    std::ofstream(root / "global.ini") << "[terminal]\nwidth=101\n";
    std::ofstream(profile) << "[general]\ntype=ssh\n[ssh]\naddress=old.example\nusername=old-user\n";
    action(wxID_REFRESH);
    const bool ssh_loaded = address->GetValue() == "old.example" && user->GetValue() == "old-user";
    std::ofstream(profile) << "[general]\ntype=local\n[local]\ncommand_line=/bin/sh\n";
    action(wxID_REFRESH);
    const bool isolated = ssh_loaded && !has_page(notebook, "SSH") &&
        address->GetValue() != "old.example" && user->GetValue() != "old-user";
    if (!isolated) std::fputs("SSH fields leaked into the local connection\n", stderr);
    const bool saved_editable = change_type("SSH");
    if (saved_editable) {
      address->SetValue("new.example");
      action(wxID_OPEN);
    }
    std::ifstream unchanged(profile);
    const std::string prior(std::istreambuf_iterator<char>(unchanged), {});
    const bool trial = attempt &&
        elder_terms::general_settings_select_ssh_connection(*attempt) &&
        elder_terms::ssh_connection_settings(*attempt).endpoint.address == "new.example" && prior.find("type=local") != std::string::npos &&
        prior.find("new.example") == std::string::npos;
    if (!trial) std::fputs("Cannot try a different transport without saving\n", stderr);
    if (saved_editable) action(wxID_SAVE);
    const bool converted = saved_editable && selector->GetStringSelection() == "SSH" &&
        address->GetValue() == "new.example" && !has_page(notebook, "Local");
    if (!converted) std::fputs("Saved connection cannot change transport\n", stderr);
    if (!converted) std::exit(1);
    auto *name = dynamic_cast<wxTextCtrl *>(launcher->FindWindowByName("connection-name", launcher));
    auto *list = dynamic_cast<elder_terms::WxConnectionRows *>(launcher->FindWindowByName("connection-list", launcher));
    action(wxID_NEW);
    if (!name || !list || name->GetValue() != "New connection" ||
        list->GetStringSelection() != name->GetValue()) {
      std::fputs("New draft needs a selected, editable name in the list\n", stderr);
      std::exit(1);
    }
    command->SetValue("/bin/sh -l");
    auto *inherit = wxWindow::FindWindowByName("inherit-general-type", launcher);
    if (!inherit || !change_type("SSH")) std::exit(1);
    wxCommandEvent use_default(wxEVT_BUTTON, inherit->GetId());
    use_default.SetEventObject(inherit);
    inherit->GetEventHandler()->ProcessEvent(use_default);
    const bool retained = selector->GetStringSelection() == "Local shell" &&
        command->GetValue() == "/bin/sh -l";
    if (!retained) std::fputs("Type change erased the pending command\n", stderr);
    const bool sftp = change_type("SFTP") && has_page(notebook, "SSH") &&
        has_page(notebook, "SFTP") && has_page(notebook, "SSH proxy") &&
        notebook->GetPageCount() == 4;
    if (!sftp) std::fputs("Standalone SFTP settings are unavailable\n", stderr);
    const std::pair<wxString, int> transports[] = {
        {"Local shell", 8}, {"SSH", 9}, {"Serial", 8}, {"TELNET", 9},
        {"FTP", 3}, {"WebDAV", 3}, {"HTTP/HTTPS", 3}, {"SMB", 3}, {"NFS", 3}};
    bool tabs = true;
    for (const auto &[label, count] : transports) {
      if (!change_type(label) || notebook->GetPageCount() != static_cast<std::size_t>(count) ||
          notebook->GetPageText(0) != "General" || notebook->GetPageText(1) != (label == "Local shell" ? wxString("Local") : label) ||
          has_page(notebook, "SSH proxy") != (label != "Local shell" && label != "Serial") ||
          has_page(notebook, "Terminal") != (count >= 8)) {
        std::fprintf(stderr, "Unexpected tabs for %s\n", label.utf8_string().c_str());
        tabs = false;
      }
    }
    change_type("SFTP");
    address->SetValue("files.example");
    name->SetValue("Files");
    if (list->GetStringSelection() != name->GetValue()) std::exit(1);
    action(wxID_SAVE);
    std::ifstream file(root / "connections" / "Files.ini");
    const std::string contents(std::istreambuf_iterator<char>(file), {});
    const bool saved_sftp = contents.find("type=sftp") != std::string::npos &&
        contents.find("address=files.example") != std::string::npos &&
        address->GetValue() == "files.example" && selector->GetStringSelection() == "SFTP";
    if (!saved_sftp) std::fputs("Cannot save and reopen a standalone SFTP connection\n", stderr);
    launcher->Destroy();
    std::filesystem::remove_all(root);
    std::exit(global_kind && isolated && trial && converted &&
              retained && sftp && tabs && saved_sftp ? 0 : 1);
  }
};

wxIMPLEMENT_APP(LauncherDraftsTest);
