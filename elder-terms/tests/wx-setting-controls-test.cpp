// elder-terms: A terminal application, inspired by personal computing in the 1990s.
// Copyright (c) Kouji Matsui. (@kekyo@mi.kekyo.net)
// Under MIT.
// https://github.com/kekyo/elder-terms/

#include "../src/wx-local-launcher.h"
#include <elder-terms/settings.h>
#include <elder-terms/localization.h>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <wx/app.h>
#include <wx/button.h>
#include <wx/choice.h>
#include <wx/clrpicker.h>
#include <wx/dialog.h>
#include <wx/frame.h>
#include <wx/listbox.h>
#include <wx/notebook.h>
#include <wx/uiaction.h>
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
    const bool japanese = argc > 1 && wxString(argv[1]) == "--ja";
    if (japanese) elder_terms::initialize_localization(elder_terms::ApplicationUiLanguage::japanese);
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
    check(wxWindow::FindWindowByLabel(wxString::FromUTF8(
              japanese ? "SSH proxyを使用" : "Use SSH proxy"), launcher),
          "The SSH proxy switch needs its own label");
    if (japanese) {
      auto *parent = find("general-icon")->GetParent();
      while (parent && !dynamic_cast<wxNotebook *>(parent)) parent = parent->GetParent();
      auto *pages = dynamic_cast<wxNotebook *>(parent);
      auto *kind = dynamic_cast<wxChoice *>(wxWindow::FindWindowByName("connection-kind", launcher));
      if (!pages || !kind || !wxWindow::FindWindowByLabel(wxString::FromUTF8("接続名"), launcher))
        std::exit(1);
      if (launcher->GetClientSize().x < launcher->FromDIP(900) ||
          launcher->GetClientSize().y < launcher->FromDIP(560)) {
        std::fputs("The initial launcher is smaller than the GTK layout\n", stderr);
        passed = false;
      }
      for (unsigned int type = 0; type < kind->GetCount(); ++type) {
        kind->SetSelection(type);
        wxCommandEvent event(wxEVT_CHOICE, kind->GetId());
        event.SetEventObject(kind);
        kind->GetEventHandler()->ProcessEvent(event);
        for (std::size_t index = 0; index < pages->GetPageCount(); ++index) {
          if (type != 0 && index != 1) continue;
          pages->SetSelection(index);
          auto *page = wxWindow::FindWindowByName("settings-form", pages->GetPage(index));
          if (!page) std::exit(1);
          launcher->Layout();
          wxYield();
          for (auto *field : page->GetChildren()) {
            if (!field->IsShownOnScreen()) continue;
            if (field->GetScreenRect().GetRight() < pages->GetScreenRect().GetRight() &&
                (!dynamic_cast<wxButton *>(field) || field->GetSize().x >= field->GetBestSize().x)) continue;
            std::fprintf(stderr, "Clipped %s control %s at %d with page width %d\n",
                pages->GetPageText(index).utf8_string().c_str(), field->GetName().utf8_string().c_str(),
                field->GetRect().GetRight(), page->GetClientSize().x);
            passed = false;
            break;
          }
        }
      }
      launcher->Destroy();
      std::filesystem::remove_all(root);
      std::exit(passed ? 0 : 1);
    }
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
    const auto click = [](wxWindow *button) {
      wxCommandEvent event(wxEVT_BUTTON, button->GetId());
      event.SetEventObject(button);
      button->GetEventHandler()->ProcessEvent(event);
    };
    auto *record = find("terminal-zoom_in_key-record");
    check(record && find("general-open_connection-record") && find("terminal-send_break_key-record"),
          "Shortcut capture is unavailable");
    if (record) {
      CallAfter([] {
        wxUIActionSimulator simulator;
        simulator.Char(WXK_F8, wxMOD_CONTROL | wxMOD_SHIFT);
      });
      click(record);
      auto *entry = dynamic_cast<wxTextCtrl *>(find("terminal-zoom_in_key"));
      check(entry && entry->GetValue() == "ctrl+shift+F8", "Captured shortcut lost a modifier or key");
      click(find("terminal-zoom_in_key-clear"));
      check(entry->GetValue().empty(), "Shortcut could not be disabled");
      click(wxWindow::FindWindowByName("inherit-terminal-zoom_in_key", launcher));
    }
    auto *edit_fonts = find("terminal-font_families-edit");
    check(edit_fonts, "Missing font family editor");
    if (edit_fonts) {
      auto *fonts = dynamic_cast<wxTextCtrl *>(find("terminal-font_families"));
      fonts->SetValue("Monospace\nSerif");
      CallAfter([&] {
        auto *list = dynamic_cast<wxListBox *>(wxWindow::FindWindowByName("font-families"));
        auto *installed = dynamic_cast<wxChoice *>(wxWindow::FindWindowByName("installed-fonts"));
        if (!list || !installed || installed->IsEmpty()) std::exit(1);
        list->SetSelection(1);
        click(wxWindow::FindWindowByName("font-up"));
        check(list->GetString(0) == "Serif", "Font order did not change");
        installed->SetSelection(0);
        click(wxWindow::FindWindowByName("font-add"));
        check(list->GetCount() == 3 && list->GetString(2) == installed->GetStringSelection(),
              "Installed font was not added");
        click(wxWindow::FindWindowByName("font-remove"));
        dynamic_cast<wxDialog *>(wxGetTopLevelParent(list))->EndModal(wxID_OK);
      });
      click(edit_fonts);
      check(fonts->GetValue() == "Serif\nMonospace", "Edited fonts were not returned in display order");
    }
    auto *zoom_out = dynamic_cast<wxTextCtrl *>(find("terminal-zoom_out_key"));
    if (!zoom_out) std::exit(1);
    const auto before = find("terminal-send_break_key")->GetBackgroundColour();
    zoom_out->SetValue("ctrl+equal");
    check(find("terminal-send_break_key")->GetBackgroundColour() == before &&
          find("terminal-zoom_in_key")->GetBackgroundColour() != before &&
          zoom_out->GetBackgroundColour() != before,
          "Only the two conflicting shortcuts should be marked");
    check(!launcher->FindWindow(wxID_OPEN)->IsEnabled() &&
          !launcher->FindWindow(wxID_SAVE)->IsEnabled(), "Duplicate shortcuts were accepted");
    action(wxID_OPEN);
    check(opened == 0, "Keyboard launch ignored duplicate shortcuts");
    zoom_out->SetValue("ctrl+minus");
    action(wxID_SAVE);
    action(wxID_OPEN);
    check(opened == 1, "Repaired settings could not launch");
    const auto change = [&](const wxString &value) {
      auto *choice = dynamic_cast<wxChoice *>(kind);
      if (!choice || !choice->SetStringSelection(value)) std::exit(1);
      wxCommandEvent event(wxEVT_CHOICE, choice->GetId());
      event.SetEventObject(choice);
      choice->GetEventHandler()->ProcessEvent(event);
    };
    const auto field = [&](const wxString &id) {
      auto *text = dynamic_cast<wxTextCtrl *>(find(id));
      if (!text) std::exit(1);
      return text;
    };
    check(field("terminal-encoding")->IsShown() && find("terminal-encoding-choices"),
          "Character encoding should support both selection and typing");
    change("FTP");
    field("ftp-tls_mode")->SetValue("none");
    check(!field("ftp-tls_min_version")->IsEnabled() &&
          !find("ftp-ca_file-browse")->IsEnabled(), "Plain FTP should disable TLS controls");
    field("ftp-tls_mode")->SetValue("implicit");
    check(field("ftp-tls_min_version")->IsEnabled() &&
          !field("ftp-tls_auth_order")->IsEnabled(), "Implicit FTPS should disable AUTH order");
    field("ftp-tls_mode")->SetValue("explicit");
    check(field("ftp-tls_auth_order")->IsEnabled(), "Explicit FTPS should enable AUTH order");
    const auto set_mode = [&](const wxString &name, int index) {
      auto *mode = dynamic_cast<wxChoice *>(find(name + "-mode"));
      if (!mode) return false;
      mode->SetSelection(index);
      wxCommandEvent event(wxEVT_CHOICE, mode->GetId());
      event.SetEventObject(mode);
      mode->GetEventHandler()->ProcessEvent(event);
      return true;
    };
    check(set_mode("ftp-ca_file", 1) && find("ftp-ca_file-browse")->IsEnabled(),
          "Cannot select a custom FTP certificate");
    check(set_mode("ftp-ca_file", 0) && !find("ftp-ca_file-browse")->IsEnabled(),
          "The system CA store should disable file selection");
    check(set_mode("ftp-tls_cipher_list", 1) && field("ftp-tls_cipher_list")->IsEnabled(),
          "Custom cipher list cannot be edited");
    field("ftp-tls_cipher_list")->SetValue("DEFAULT");
    check(set_mode("ftp-tls_cipher_list", 0) && field("ftp-tls_cipher_list")->GetValue().empty(),
          "Library default should clear the custom cipher list");
    check(!field("ssh_proxy-address")->IsEnabled(), "Disabled proxy must lock endpoint");
    field("ssh_proxy-enabled")->SetValue("true");
    check(field("ssh_proxy-address")->IsEnabled(), "Cannot edit proxy endpoint");
    field("ssh_proxy-enabled")->SetValue("false");
    change("HTTP/HTTPS");
    field("http-base_url")->SetValue("http://example.test/files/");
    field("http-start_url")->SetValue("data.txt");
    check(!field("http-username")->IsEnabled() && !field("http-ca_file")->IsEnabled(),
          "Anonymous plain HTTP must disable credentials and TLS");
    check(find("http-url") && field("http-url")->GetValue() == "http://example.test/files/data.txt",
          "HTTP URL preview is missing or stale");
    change("WebDAV");
    field("webdav-address")->SetValue("2001:db8::1");
    field("webdav-port")->SetValue("8443");
    field("webdav-scheme")->SetValue("https");
    field("webdav-base_path")->SetValue("/files/");
    field("webdav-remote_directory")->SetValue("/two words");
    check(find("webdav-url") && field("webdav-url")->GetValue() ==
          "https://[2001:db8::1]:8443/files/two%20words", "WebDAV preview should escape paths and IPv6");
    change("NFS");
    field("nfs-version")->SetValue("4.0");
    check(!field("nfs-mount_port")->IsEnabled() && field("nfs-namespace_path")->IsEnabled(),
          "NFS v4 still offers MOUNT");
    check(!field("nfs-known_namespace_paths")->IsEnabled() &&
          set_mode("nfs-known_namespace_paths", 1) && field("nfs-known_namespace_paths")->IsEnabled(),
          "Cannot override the inherited NFS path list");
    field("nfs-known_namespace_paths")->SetValue("/public");
    check(set_mode("nfs-known_namespace_paths", 0) && !field("nfs-known_namespace_paths")->IsEnabled() &&
          field("nfs-known_namespace_paths")->GetValue().empty(), "Cannot revert to the NFS default list");
    field("nfs-version")->SetValue("3");
    check(field("nfs-mount_port")->IsEnabled() && !field("nfs-namespace_path")->IsEnabled(),
          "NFS v3 still offers a v4 namespace");
    change("Local shell");
    std::ofstream(root / "global.ini") << "[terminal]\nwidth=99\n";
    action(wxID_OPEN);
    check(opened == 1, "Launch used stale inherited settings");
    launcher->Destroy();
    std::filesystem::remove_all(root);
    std::exit(passed ? 0 : 1);
  }
};

wxIMPLEMENT_APP(SettingControlsTest);
