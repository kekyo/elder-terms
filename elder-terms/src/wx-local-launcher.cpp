// elder-terms: A terminal application, inspired by personal computing in the 1990s.
// Copyright (c) Kouji Matsui. (@kekyo@mi.kekyo.net)
// Under MIT.
// https://github.com/kekyo/elder-terms/

#include "wx-local-launcher.h"
#include "wx-launcher-desktop.h"
#include "wx-launcher-rules.h"
#include "wx-launcher-global.h"
#include "wx-setting-controls.h"
#ifdef __WXGTK__
#include "wx-address-chooser.h"
#endif
#include "../../shared/src/settings-widget/settings-presentation.h"
#include "../../shared/src/settings-widget/connection-url.h"
#include "wx-serial-ports.h"
#include "connection-catalog.h"
#include "../../elder-terms-terminal/src/wx/terminal-host.h"
#include "../../shared/src/settings/settings-path.h"
#include <elder-terms/settings.h>
#include <elder-terms/application-version.h>

#include <algorithm>
#include <array>
#include <deque>
#include <memory>
#include <glib.h>
#include <wx/button.h>
#include <wx/accel.h>
#include <wx/artprov.h>
#include <wx/choice.h>
#include <wx/frame.h>
#include <wx/listbox.h>
#include <wx/menu.h>
#include <wx/msgdlg.h>
#include <wx/notebook.h>
#include <wx/panel.h>
#include <wx/sizer.h>
#include <wx/scrolwin.h>
#include <wx/splitter.h>
#include <wx/stattext.h>
#include <wx/stdpaths.h>
#include <wx/utils.h>
#include <wx/textctrl.h>
#ifdef __WXGTK__
#include <gtk/gtk.h>
#include "connection-repository.h"
#include "wx-connection-list.h"
#include "wx-connection-icon.h"
#include <elder-terms/serial-device-event-monitor.h>
#include <wx/statbmp.h>
#endif

namespace elder_terms {

static bool load_launcher_store(SettingsStore *store,
                              const std::filesystem::path &global_path,
                              const std::optional<std::filesystem::path> &profile_path,
                              std::string *reason) {
  try {
    *store = create_inherited_settings_store(launcher_connection_definitions(), global_path);
  } catch (const std::exception &error) {
    *reason = error.what();
    return false;
  }
  auto context = std::make_shared<SettingsThemeContext>();
#ifdef __WXGTK__
  context->global = load_global_settings(global_path, 12).store;
#else
  context->global = *store;
#endif
  context->global_path = global_path;
  context->theme_path = global_path.parent_path() / "theme.ini";
  context->catalog = load_settings_themes(context->theme_path, context->global);
  store->theme_context = context;
  if (!profile_path) return true;
  GError *error = nullptr;
  std::unique_ptr<GKeyFile, decltype(&g_key_file_unref)> file(g_key_file_new(), g_key_file_unref);
  const auto profile_name = glib_filename(*profile_path);
  if (!g_key_file_load_from_file(file.get(), profile_name.c_str(),
                                 G_KEY_FILE_NONE, &error)) {
    *reason = error && error->message ? error->message : "Cannot load connection";
    g_clear_error(&error);
    return false;
  }
  std::vector<std::string> warnings;
  // Preserve invalid connection values for correction. Never display or
  // persist a fallback in place of a malformed value from disk.
  for (auto &entry : store->entries) entry.definition.retain_invalid = true;
  load_settings_store_from_key_file(store, file.get(), &warnings);
  load_connection_rules_from_key_file(store, file.get(), &warnings);
  if (!selected_settings_theme(*store).empty() && !rebase_settings_theme(store, context)) {
    *reason = "Unavailable theme: " + selected_settings_theme(*store);
    return false;
  }
  const auto kind = setting_string_value_or_default(*store, general_type_setting_key(), "local");
  for (const auto &entry : store->entries) {
    const auto &key = entry.definition.key;
    if ((key.section == kind || (kind == "sftp" && key.section == "ssh") ||
         key.section == "general") && !entry.validation_error.empty()) {
      *reason = "Invalid [" + key.section + "] " + key.name +
                ": " + entry.validation_error;
      return false;
    }
  }
  return true;
}

class LocalLauncher final : public wxFrame {
  struct Field {
    SettingKey key;
    wxTextCtrl *text = nullptr;
    wxButton *reset = nullptr;
    wxChoice *list_mode = nullptr;
    bool edited = false;
  };
  const std::filesystem::path directory;
  const WxLocalProfileOpener connect_local;
  std::function<std::string(const SettingsStore &, bool)> apply_runtime;
  bool runtime_save = false;
  const std::function<bool(const RemoteConnectionProfile &)> connect_remote;
  std::vector<ConnectionProfile> profiles;
  std::optional<std::filesystem::path> current;
  SettingsStore store;
#ifndef __WXGTK__
  wxListBox *list;
#else
  WxConnectionRows *list;
  std::unique_ptr<WxConnectionList> actions;
  wxStaticBitmap *icon_preview = nullptr;
  wxTextCtrl *icon_editor = nullptr;

  void show_icon() {
    const auto value = icon_editor->GetValue();
    list->set_icon(selected_index(), value.utf8_string(), icon_preview);
  }
#endif
  wxNotebook *pages;
  wxTextCtrl *name;
  const std::vector<std::string> connection_types = labeled_setting_choices(general_type_setting_key());
  wxChoice *connection_kind;
  wxButton *inherit_kind;
  wxChoice *theme;
  wxButton *save;
  wxButton *open;
  Field command{local_command_line_setting_key()};
  Field type{local_terminal_type_setting_key()};
  std::array<Field, 5> ssh_fields{{
      {ssh_address_setting_key()}, {ssh_port_setting_key()},
      {ssh_username_setting_key()}, {ssh_identity_file_setting_key()},
      {ssh_terminal_type_setting_key()}}};
  std::array<Field, 3> telnet_fields{{
      {telnet_address_setting_key()}, {telnet_port_setting_key()},
      {telnet_terminal_type_setting_key()}}};
  std::array<Field, 9> serial_fields{{
      {serial_device_setting_key()}, {serial_device_match_mode_setting_key()},
      {serial_device_usb_serial_setting_key()}, {serial_baudrate_setting_key()},
      {serial_bits_setting_key()}, {serial_parity_setting_key()},
      {serial_stop_bit_setting_key()}, {serial_flow_control_setting_key()},
      {serial_carrier_detect_setting_key()}}};
#ifdef _WIN32
  wxChoice *serial_ports = nullptr;
#elif defined(__WXGTK__)
  wxChoice *serial_choices = nullptr;
  wxStaticText *current_node = nullptr;
  wxStaticText *stable_id = nullptr;
  // Hotplug can change the displayed metadata without editing the profile.
  std::string serial_identity;
  std::vector<SerialDeviceChoice> available_devices;
  std::unique_ptr<SerialDeviceEventMonitor> device_monitor;
#endif
  std::array<Field, 15> ftp_fields{{
      {ftp_address_setting_key()}, {ftp_port_setting_key()},
      {ftp_username_setting_key()}, {ftp_tls_mode_setting_key()},
      {ftp_certificate_error_action_setting_key()},
      {ftp_local_directory_setting_key()}, {ftp_remote_directory_setting_key()},
      {ftp_data_connection_mode_setting_key()}, {ftp_ca_file_setting_key()},
      {ftp_tls_min_version_setting_key()}, {ftp_tls_max_version_setting_key()},
      {ftp_tls_auth_order_setting_key()}, {ftp_tls_compatibility_setting_key()},
      {ftp_tls_cipher_list_setting_key()}, {ftp_tls13_cipher_list_setting_key()}}};
  std::array<Field, 9> http_fields{{
      {http_setting_key("base_url")}, {http_setting_key("start_url")},
      {http_setting_key("authentication")}, {http_setting_key("username")},
      {http_setting_key("local_directory")}, {http_setting_key("ca_file")},
      {http_setting_key("certificate_error_action")},
      {http_setting_key("connect_timeout_seconds")},
      {http_setting_key("idle_timeout_seconds")}}};
  std::array<Field, 12> webdav_fields{{
      {webdav_setting_key("scheme")}, {webdav_setting_key("address")},
      {webdav_setting_key("port")}, {webdav_setting_key("base_path")},
      {webdav_setting_key("authentication")},
      {webdav_setting_key("username")}, {webdav_setting_key("local_directory")},
      {webdav_setting_key("remote_directory")}, {webdav_setting_key("ca_file")},
      {webdav_setting_key("certificate_error_action")},
      {webdav_setting_key("connect_timeout_seconds")},
      {webdav_setting_key("idle_timeout_seconds")}}};
  std::array<Field, 12> smb_fields{{
      {smb_setting_key("version")}, {smb_setting_key("address")},
      {smb_setting_key("port")}, {smb_setting_key("netbios_name")},
      {smb_setting_key("domain")}, {smb_setting_key("username")},
      {smb_setting_key("local_directory")},
      {smb_setting_key("remote_directory")},
      {smb_setting_key("require_signing")},
      {smb_setting_key("require_encryption")},
      {smb_setting_key("connect_timeout_seconds")},
      {smb_setting_key("idle_timeout_seconds")}}};
  std::array<Field, 18> nfs_fields{{
      {nfs_setting_key("version")}, {nfs_setting_key("address")},
      {nfs_setting_key("nfs_port")}, {nfs_setting_key("mount_port")},
      {nfs_setting_key("require_reserved_port")},
      {nfs_setting_key("export_path")}, {nfs_setting_key("known_exports")},
      {nfs_setting_key("discover_exports")},
      {nfs_setting_key("namespace_path")},
      {nfs_setting_key("known_namespace_paths")},
      {nfs_setting_key("discover_namespace")},
      {nfs_setting_key("filename_encoding")},
      {nfs_setting_key("local_directory")}, {nfs_setting_key("uid")},
      {nfs_setting_key("gid")}, {nfs_setting_key("supplementary_gids")},
      {nfs_setting_key("connect_timeout_seconds")},
      {nfs_setting_key("request_timeout_seconds")}}};
  wxTextCtrl *http_url = nullptr;
  wxTextCtrl *webdav_url = nullptr;
  wxStaticText *proxy_notice = nullptr;
  std::deque<Field> shared_fields;
  WxLauncherRules *macro_editor = nullptr;
  WxLauncherRules *link_editor = nullptr;
  bool control_available = false;
  bool dirty = false;
  std::string selected_kind = "local";
  std::unique_ptr<WxLauncherDesktop> desktop;

  struct Page {
    wxPanel *content;
    wxString title;
    std::string group;
    wxWindow *panel() const { return content->GetParent(); }
  };
  std::vector<Page> tabs;
  std::vector<Field *> fields;

  bool visible_group(const std::string &group) const {
    if (group == "terminal")
      return selected_kind == "ssh" || selected_kind == "telnet" ||
          selected_kind == "serial" || selected_kind == "local";
    if (group == "ssh_proxy") return selected_kind != "serial" && selected_kind != "local";
    return group == selected_kind || (group == "ssh" && selected_kind == "sftp");
  }

  void show_kind() {
    inherit_kind->Enable(!apply_runtime && setting_has_explicit_value(store, general_type_setting_key()));
    const auto index = std::find(connection_types.begin(), connection_types.end(), selected_kind);
    connection_kind->SetSelection(index == connection_types.end() ? wxNOT_FOUND :
                                  static_cast<int>(index - connection_types.begin()));
    // Keep the controls alive when a transport temporarily hides their page.
    // Staying on General also lets the user continue choosing with the keyboard.
    pages->ChangeSelection(0);
    for (const auto &tab : tabs) {
      const int position = pages->FindPage(tab.panel());
      if (position != wxNOT_FOUND && !visible_group(tab.group)) {
        pages->RemovePage(position);
        tab.panel()->Hide();
      }
    }
    std::size_t next = 1;
    for (const auto &tab : tabs) {
      if (!visible_group(tab.group)) continue;
      if (pages->FindPage(tab.panel()) == wxNOT_FOUND) {
        tab.panel()->Show();
        pages->InsertPage(next, tab.panel(), tab.title);
      }
      ++next;
    }
    auto *ssh = ssh_fields.back().text->GetParent();
    auto *form = ssh->GetSizer();
    // The SSH endpoint is shared with SFTP, which has no terminal type.
    const auto count = form->GetItemCount();
    form->Show(count - 2, selected_kind != "sftp");
    form->Show(count - 1, selected_kind != "sftp");
    ssh->Layout();
    pages->Layout();
#ifdef __WXGTK__
    // New scrolling notebook tabs must be allocated before GTK paints them.
    if (pages->IsShownOnScreen())
      gtk_container_check_resize(GTK_CONTAINER(pages->GetHandle()));
#endif
#ifdef _WIN32
    if (selected_kind == "serial") refresh_serial_ports();
#elif defined(__WXGTK__)
    if (device_monitor) {
      if (selected_kind == "serial") {
        device_monitor->start();
        update_devices(false);
      } else {
        device_monitor->stop();
      }
    }
#endif
  }

  bool confirm_discard() {
    return !dirty || wxMessageBox(wx_ui_text("Discard unsaved changes?"), wx_ui_text("Connections"),
        wxYES_NO | wxNO_DEFAULT | wxICON_QUESTION, this) == wxYES;
  }

  void title() {
    if (apply_runtime) {
      SetTitle((dirty ? "* " : "") + wx_ui_text("Connection settings") + " - " + name->GetValue());
      return;
    }
    const auto label = current ? name->GetValue() : wx_ui_text("New connection");
    SetTitle((dirty ? "* " : "") + label + " - elder-terms");
  }

  wxTextCtrl *add_url_preview(wxPanel &page, const wxString &section) {
    auto *form = page.GetSizer();
    form->Add(new wxStaticText(&page, wxID_ANY, wx_ui_text("Connection URL")), 0,
              wxALIGN_CENTER_VERTICAL | wxLEFT, FromDIP(8));
    auto *url = new wxTextCtrl(&page, wxID_ANY, "", wxDefaultPosition, wxDefaultSize, wxTE_READONLY);
    url->SetName("setting-" + section + "-url");
    form->Add(url, 1, wxEXPAND | wxRIGHT, FromDIP(8));
    return url;
  }

  void update_protocol_controls(const SettingsStore &draft) {
    const auto enable = [&](const Field &field, bool applicable) {
      // Keep every action on the row in step with its input. Reset is
      // meaningful only for an explicit value or an outstanding edit.
      const bool active = applicable && !apply_runtime;
      enable_wx_setting_row(*field.text, active);
      const bool explicit_value = field.edited || setting_has_explicit_value(draft, field.key);
      field.reset->Enable(active && explicit_value);
      if (field.list_mode) {
        field.list_mode->SetSelection(explicit_value ? 1 : 0);
        field.text->Enable(active && explicit_value);
      }
    };
    const bool proxy = setting_boolean_value_or_default(draft, ssh_proxy_setting_key("enabled"), false);
    for (const auto &field : shared_fields)
      if (field.key.section == "ssh_proxy") enable(field, field.key.name == "enabled" || proxy);
    proxy_notice->Show(selected_kind == "smb");
    if (selected_kind == "ftp") {
      const auto mode = ftp_connection_settings(draft).tls_mode;
      for (const auto &field : ftp_fields) {
        const auto &key = field.key.name;
        const bool tls = (key.starts_with("tls") && key != "tls_mode") ||
            key == "certificate_error_action" || key == "ca_file";
        enable(field, !tls || (mode != FtpTlsMode::none &&
               (key != "tls_auth_order" || mode == FtpTlsMode::explicit_tls)));
      }
    } else if (selected_kind == "http" || selected_kind == "webdav") {
      const auto update = [&](const auto &controls, const auto &settings, bool auth,
                              wxTextCtrl &preview, const std::string &url) {
        for (const auto &field : controls) {
          const auto &key = field.key.name;
          const bool tls = key == "ca_file" || key == "certificate_error_action";
          enable(field, (!tls || settings.scheme == "https") && (key != "username" || auth));
        }
        preview.ChangeValue(url.empty() || !settings.validation_errors.empty()
            ? wx_ui_text("Complete the connection settings to preview the URL") : wxString::FromUTF8(url));
      };
      if (selected_kind == "http") {
        const auto http = http_connection_settings(draft);
        update(http_fields, http, http.authentication != HttpAuthentication::none, *http_url, http.start_url);
      } else {
        const auto dav = webdav_connection_settings(draft);
        update(webdav_fields, dav, dav.authentication != WebdavAuthentication::none, *webdav_url,
               webdav_url_preview(dav));
      }
    } else if (selected_kind == "nfs") {
      const bool v4 = nfs_connection_settings(draft).version == "4.0";
      for (const auto &field : nfs_fields) {
        const auto &key = field.key.name;
        if (key == "filename_encoding") continue;
        enable(field, v4 ? key != "export_path" && key != "known_exports" &&
                key != "discover_exports" && key != "mount_port" :
                key != "namespace_path" && key != "known_namespace_paths" && key != "discover_namespace");
      }
    }
  }

  void update_actions() {
    auto draft = store;
    wxString reason;
    const auto valid = update_candidate(&draft, reason);
    open->Enable(valid);
    save->Enable(valid && (apply_runtime ? runtime_save : dirty || !current));
    SetStatusText(!valid ? reason : dirty ? wx_ui_text("Unsaved changes") : wxString());
  }

  void changed() {
    dirty = true;
    title();
    update_actions();
  }

  void error(const wxString &message) {
    SetTitle(wx_ui_text("Invalid settings") + " - elder-terms");
    SetStatusText(message);
  }

  void show_field(Field &field) {
    const auto found = std::find_if(store.entries.begin(), store.entries.end(), [&](const auto &entry) {
      return entry.definition.key.section == field.key.section && entry.definition.key.name == field.key.name;
    });
    if (found == store.entries.end()) return;
    field.text->ChangeValue(wxString::FromUTF8(found->invalid_raw_value.value_or(wx_setting_text(found->value))));
    field.reset->Enable(setting_has_explicit_value(store, field.key));
    const auto fallback = found->fallback_invalid_raw_value.value_or(wx_setting_text(found->fallback_value));
    const auto label = wxString::FromUTF8(setting_fallback_label(store, field.key, fallback));
    field.reset->SetToolTip(label);
    field.text->SetToolTip(label);
    sync_wx_setting_controls(*field.text);
#ifdef __WXGTK__
    if (field.text == icon_editor) show_icon();
    if (field.text == serial_fields[2].text) {
      serial_identity = field.text->GetValue().utf8_string();
      if (selected_kind == "serial") update_devices(false);
    }
#endif
    field.edited = false;
  }

  void add_field(wxPanel &page, Field &field) {
    const auto &key = field.key;
    const auto label = wx_setting_label(key);
    const auto gap = FromDIP(8);
    fields.push_back(&field);
    auto *sizer = page.GetSizer();
    sizer->Add(new wxStaticText(&page, wxID_ANY, label), 0,
               wxALIGN_CENTER_VERTICAL | wxLEFT, gap);
    auto *line = new wxBoxSizer(wxHORIZONTAL);
    const bool multiple = (field.key.section == "terminal" && field.key.name == "font_families") ||
        (field.key.section == "nfs" &&
        (field.key.name == "known_exports" ||
         field.key.name == "known_namespace_paths" ||
         field.key.name == "supplementary_gids"));
    field.text = new wxTextCtrl(&page, wxID_ANY, wxEmptyString,
                                wxDefaultPosition, wxDefaultSize,
                                multiple ? wxTE_MULTILINE : 0);
    field.text->SetName(wxString::FromUTF8(
        "setting-" + field.key.section + "-" + field.key.name));
    if (field.key.section == "serial" && field.key.name == "device")
      field.text->SetName("serial-device");
    field.text->SetMinSize(wxSize(FromDIP(55), multiple ? FromDIP(56) : -1));
    field.reset = new wxButton(&page, wxID_ANY, wx_ui_text("Inherit"), wxDefaultPosition,
                               wxDefaultSize, wxBU_EXACTFIT);
    field.reset->SetName(wxString::FromUTF8(
        "inherit-" + field.key.section + "-" + field.key.name));
#ifdef __WXGTK__
    if (key.section == "general" && key.name == "icon") {
      icon_editor = field.text;
      icon_preview = new wxStaticBitmap(&page, wxID_ANY, wx_connection_thumbnail("default", FromDIP(28)));
      line->Add(icon_preview, 0, wxALIGN_CENTER_VERTICAL | wxRIGHT, gap);
      auto *choose = new wxButton(&page, wxID_ANY, wx_ui_text("Choose icon…"),
                                   wxDefaultPosition, wxDefaultSize, wxBU_EXACTFIT);
      choose->Bind(wxEVT_BUTTON, [this](wxCommandEvent &) { choose_connection_icon(*icon_editor); });
      line->Add(choose, 0, wxALIGN_CENTER_VERTICAL | wxRIGHT, gap);
      field.reset->SetLabel(wx_ui_text("Default icon"));
    }
#endif
    line->Add(field.text, 1, wxALIGN_CENTER_VERTICAL);
    const auto definition = std::find_if(store.entries.begin(), store.entries.end(),
        [&key](const auto &entry) {
          return entry.definition.key.section == key.section && entry.definition.key.name == key.name;
        });
    if (definition != store.entries.end()) add_wx_setting_controls(*line, *field.text, definition->definition);
#ifdef __WXGTK__
    if (key.name == "address" && (key.section == "ssh" || key.section == "telnet" ||
        key.section == "ftp" || key.section == "webdav" || key.section == "smb" || key.section == "nfs")) {
      auto *choose = new wxButton(&page, wxID_ANY,
          wxString::FromUTF8(settings_ui_text(SettingsUiText::ip_scan)), wxDefaultPosition, wxDefaultSize, wxBU_EXACTFIT);
      choose->SetName(wxString::FromUTF8("choose-address-" + key.section));
      choose->Enable(!GetParent());
      choose->Bind(wxEVT_BUTTON, [&field](wxCommandEvent &) { choose_wx_address(*field.text); });
      line->Add(choose, 0, wxLEFT | wxALIGN_CENTER_VERTICAL, gap);
    }
    if (field.text == serial_fields[2].text) {
      // The USB identity is inherited or replaced together with the device.
      field.text->SetEditable(false);
      field.reset->Hide();
    } else
#endif
    if (multiple && key.section == "nfs") {
      field.list_mode = new wxChoice(&page, wxID_ANY);
      field.list_mode->SetName(field.text->GetName() + "-mode");
      field.list_mode->Append(wx_ui_text("Inherit"));
      field.list_mode->Append(wx_ui_text("Custom"));
      line->Add(field.list_mode, 0, wxLEFT | wxALIGN_CENTER_VERTICAL, gap);
      field.list_mode->Bind(wxEVT_CHOICE, [this, &field](wxCommandEvent &) {
        if (field.list_mode->GetSelection() == 0) {
          clear_explicit_setting_value(&store, field.key);
          show_field(field);
        } else field.edited = true;
        changed();
      });
      field.reset->Hide();
    } else line->Add(field.reset, 0, wxLEFT | wxALIGN_CENTER_VERTICAL, gap);
    sizer->Add(line, 1, wxEXPAND | wxRIGHT, gap);
    field.text->Bind(wxEVT_TEXT, [this, &field](wxCommandEvent &) {
#ifdef _WIN32
      if (serial_ports && field.key.section == "serial" && field.key.name == "device" &&
          serial_ports->GetSelection() != wxNOT_FOUND &&
          serial_ports->GetStringSelection() != field.text->GetValue())
        serial_ports->SetSelection(wxNOT_FOUND);
#endif
#ifdef __WXGTK__
      if (field.text == icon_editor) show_icon();
      if (field.text == serial_fields[1].text) update_devices(true);
      if (field.text == serial_fields[0].text && serial_choices) select_device(true);
#endif
      sync_wx_setting_controls(*field.text, false);
      field.reset->Enable();
      field.edited = true;
      changed();
    });
    field.reset->Bind(wxEVT_BUTTON, [this, &field](wxCommandEvent &) {
      clear_explicit_setting_value(&store, field.key);
      show_field(field);
#ifdef __WXGTK__
      if (field.text == serial_fields[0].text) {
        clear_explicit_setting_value(&store, serial_fields[2].key);
        show_field(serial_fields[2]);
      } else if (field.text == serial_fields[1].text) update_devices(true);
#endif
      changed();
    });
  }

#ifdef _WIN32
  void refresh_serial_ports() {
    if (!serial_ports) return;
    serial_ports->Clear();
    for (const auto &port : list_wx_serial_ports())
      serial_ports->Append(wxString::FromUTF8(port));
    serial_ports->Enable(!serial_ports->IsEmpty());
  }
#elif defined(__WXGTK__)
  static int unique_adapter(const std::vector<SerialDeviceChoice> &choices, const std::string &identity) {
    int result = wxNOT_FOUND;
    if (identity.empty()) return result;
    for (std::size_t index = 0; index < choices.size(); ++index) {
      if (choices[index].usb_serial != identity) continue;
      if (result != wxNOT_FOUND) return wxNOT_FOUND;
      result = static_cast<int>(index);
    }
    return result;
  }

  void select_device(bool changed_path) {
    const auto path = serial_fields[0].text->GetValue().utf8_string();
    if (changed_path) serial_identity.clear();
    int selection = wxNOT_FOUND;
    for (std::size_t index = 0; index < available_devices.size(); ++index) {
      if (available_devices[index].target_path == path) {
        selection = static_cast<int>(index);
        break;
      }
    }
    if (selection == wxNOT_FOUND && serial_fields[1].text->GetValue() == "by-id")
      selection = unique_adapter(available_devices, serial_identity);
    serial_choices->SetSelection(selection);
    const auto identity = selection == wxNOT_FOUND ? serial_identity :
        available_devices[selection].usb_serial.value_or(serial_identity);
    if (changed_path) {
      serial_identity = identity;
      serial_fields[2].edited = true;
    }
    auto *usb = serial_fields[2].text;
    usb->ChangeValue(identity.empty() ? wx_ui_text("Unavailable") : wxString::FromUTF8(identity));
    usb->SetToolTip(usb->GetValue());
    const auto actual = selection == wxNOT_FOUND ? path : available_devices[selection].target_path;
    const auto show = [](wxStaticText *label, const std::optional<std::string> &value) {
      auto text = value ? wxString::FromUTF8(*value) : wx_ui_text("Unavailable");
      label->SetLabelText(text);
      label->SetToolTip(text);
    };
    auto node = resolve_serial_device_current_node(actual);
    auto stable = resolve_serial_device_target_for_mode(SerialDeviceMatchMode::stable_id, actual);
    if (!stable && !identity.empty()) {
      // A port may disappear while the adapter is still identifiable.
      // Report its metadata, but never replace the requested port.
      const auto choices = list_serial_device_choices(SerialDeviceMatchMode::stable_id);
      const auto index = unique_adapter(choices, identity);
      if (index != wxNOT_FOUND) {
        stable = choices[index].target_path;
        if (!node) node = choices[index].current_node;
      }
    }
    show(current_node, node);
    show(stable_id, stable);
  }

  void update_devices(bool convert_target) {
    if (!serial_choices || selected_kind != "serial") return;
    const auto mode = parse_serial_device_match_mode(serial_fields[1].text->GetValue().utf8_string())
        .value_or(SerialDeviceMatchMode::exact_path);
    available_devices = list_serial_device_choices(mode);
    serial_choices->Clear();
    for (const auto &device : available_devices)
      serial_choices->Append(wxString::FromUTF8(device.display_label));
    serial_choices->Enable(!available_devices.empty());
    // Device events must never rewrite the draft. Only a deliberate change
    // of identification mode converts the stored path or clears it.
    const auto path = serial_fields[0].text->GetValue().utf8_string();
    if (convert_target && !path.empty()) {
      const auto mapped = resolve_serial_device_target_for_mode(mode, path);
      serial_fields[0].text->SetValue(wxString::FromUTF8(mapped.value_or("")));
    }
    select_device(false);
    serial_choices->GetParent()->Layout();
  }
#endif

  void show_themes() {
    theme->Clear();
    theme->Append(wx_ui_text("None"));
    const auto id = selected_settings_theme(store);
    int selected = 0;
    if (store.theme_context && store.theme_context->catalog.loaded) {
      for (const auto &item : store.theme_context->catalog.themes) {
        const auto index = theme->Append(wxString::FromUTF8(item.name));
        if (item.id == id) selected = index;
      }
    }
    if (!id.empty() && !selected)
      selected = theme->Append(wx_ui_text("Unavailable") + ": " + wxString::FromUTF8(id));
    theme->SetSelection(selected);
    theme->Enable(theme->GetCount() > 1);
  }

  void change_theme() {
    if (!store.theme_context) return;
    const auto &catalog = store.theme_context->catalog;
    const auto index = theme->GetSelection();
    if (index == 0) clear_explicit_setting_value(&store, general_theme_setting_key());
    else if (index > 0 && static_cast<std::size_t>(index) <= catalog.themes.size() && catalog.loaded)
      set_explicit_setting_value(&store, general_theme_setting_key(), catalog.themes[index - 1].id);
    else return;
    rebase_settings_theme(&store, store.theme_context);
    selected_kind = setting_string_value_or_default(store, general_type_setting_key(), "local");
    show_kind();
    // Pending text edits have not yet been validated. Keep them while
    // recalculating fields that still inherit their value.
    for (auto *field : fields) {
      if (!field->edited) show_field(*field);
    }
    show_themes();
    changed();
  }

  void select(int index) {
    current.reset();
    dirty = false;
    if (list->GetCount() > profiles.size()) list->Delete(profiles.size());
    name->SetEditable(index == wxNOT_FOUND);
    if (index == wxNOT_FOUND) {
      auto label = wx_ui_text("New connection");
      for (int suffix = 2; list->FindString(label, true) != wxNOT_FOUND; ++suffix)
        label = wxString::Format(wx_ui_text("New connection %d"), suffix);
      name->ChangeValue(label);
      list->Append(label);
    } else {
      const auto &profile = profiles.at(index);
      current = profile.path;
      name->ChangeValue(wxString::FromUTF8(profile.name));
    }
#ifdef __WXGTK__
    if (actions) actions->observe_selection();
#endif
    list->SetSelection(selected_index());
    std::string reason;
    store = {};
    load_launcher_store(&store, directory.parent_path() / "global.ini", current, &reason);
    selected_kind = setting_string_value_or_default(store, general_type_setting_key(), "local");
    show_kind();
    // Refresh even inactive controls. Only transport changes within this
    // same draft may retain pending edits.
    for (auto *field : fields) show_field(*field);
    show_themes();
    macro_editor->load(store);
    link_editor->load(store);
    const bool valid = reason.empty();
    const bool repairable = std::any_of(store.entries.begin(), store.entries.end(),
        [](const SettingEntry &entry) { return !entry.validation_error.empty(); });
    pages->Enable(valid || repairable);
    auto draft = store;
    wxString validation;
    const bool accepted = update_candidate(&draft, validation) && valid;
    save->Enable(accepted && !current);
    open->Enable(accepted);
    if (accepted) {
      title();
      SetStatusText("F5  " + wx_ui_text("Launch") + "     Ctrl+S  " + wx_ui_text("Save"));
    } else {
      error(reason.empty() ? validation : wxString::FromUTF8(reason));
    }
  }

  int selected_index() const {
    if (current) {
      for (std::size_t i = 0; i < profiles.size(); ++i)
        if (profiles[i].path == *current) return static_cast<int>(i);
    }
    if (list->GetCount() > profiles.size()) return static_cast<int>(profiles.size());
    return wxNOT_FOUND;
  }

  void refresh_list() {
    profiles = list_connection_profiles(directory);
    list->Enable();
    list->Clear();
    for (const auto &profile : profiles) {
      list->Append(wxString::FromUTF8(profile.name));
#ifdef __WXGTK__
      const auto loaded = load_connection_profile(profile.path);
      list->set_icon(list->GetCount() - 1, general_connection_icon(loaded.store), nullptr);
#endif
    }
    if (dirty && selected_index() == wxNOT_FOUND) list->Append(name->GetValue());
    list->SetSelection(selected_index());
  }

  void reload() {
    dirty = false;
    refresh_list();
    if (desktop) desktop->refresh();
    const int index = selected_index();
    select(index == wxNOT_FOUND && !profiles.empty() ? 0 : index);
  }

  int page_index(wxWindow *control) const {
    while (control && control->GetParent() != pages) control = control->GetParent();
    return control ? pages->FindPage(control) : wxNOT_FOUND;
  }

  void focus_field(wxTextCtrl *input) {
    if (!pages->IsEnabled()) return;
    const int index = page_index(input);
    if (index != wxNOT_FOUND) pages->SetSelection(index);
    input->SetFocus();
    input->SelectAll();
  }

  void focus_setting(std::size_t index) {
    const auto section = selected_kind == "sftp" ? "ssh" : selected_kind;
    for (const auto *field : fields) {
      if (field->key.section == section && field->text->IsShown() &&
          field->text->IsEditable() && index-- == 0) {
        focus_field(field->text);
        return;
      }
    }
  }

  bool update_candidate(SettingsStore *candidate, wxString &reason) {
    std::vector<SettingValidationIssue> issues;
    for (auto *field : fields) {
      // Keep a hidden transport's unfinished draft for switching back, but
      // do not validate or persist it as part of a different connection.
      if (page_index(field->text) == wxNOT_FOUND ||
          (selected_kind == "sftp" && field == &ssh_fields.back())) continue;
      if (!field->edited) {
        const auto stored = std::find_if(candidate->entries.begin(), candidate->entries.end(),
            [&](const auto &entry) {
              return entry.definition.key.section == field->key.section &&
                  entry.definition.key.name == field->key.name;
            });
        if (stored != candidate->entries.end() && !stored->validation_error.empty())
          issues.push_back({{field->key}, stored->validation_error});
        continue;
      }
#ifdef __WXGTK__
      if (field == &serial_fields[2]) {
        set_explicit_setting_value(candidate, field->key, serial_identity);
        continue;
      }
#endif
      const auto text = field->text->GetValue().utf8_string();
      if (!wx_setting_input_complete(*field->text) || !set_wx_setting_text(candidate, field->key, text)) {
        std::string detail;
        if (field == &command) local_command_line_is_valid(text, &detail);
        issues.push_back({{field->key}, detail.empty() ? "Invalid value" : detail});
      }
    }
    update_protocol_controls(*candidate);
    if (issues.empty()) issues = wx_setting_issues(*candidate, selected_kind);
    std::vector<bool> marked(pages->GetPageCount());
    const auto mark = [&](wxWindow *page) {
      const int index = page_index(page);
      if (index != wxNOT_FOUND) marked.at(index) = true;
    };
    for (auto *field : fields) {
      const auto problem = std::find_if(issues.begin(), issues.end(), [&](const auto &issue) {
        return std::any_of(issue.fields.begin(), issue.fields.end(), [&](const auto &key) {
          return field->key.section == key.section && field->key.name == key.name;
        });
      });
      const bool invalid = problem != issues.end();
      if (invalid) mark(field->text);
      field->text->SetForegroundColour(invalid ? wxColour(84, 12, 12) : wxNullColour);
      field->text->SetBackgroundColour(invalid ? wxColour(255, 213, 213) : wxNullColour);
      if (invalid && reason.empty())
        reason = wx_setting_label(field->key) + " — " + wx_ui_text(problem->message.c_str());
    }
    wxString rule_error;
    bool valid = issues.empty();
    for (auto *editor : {macro_editor, link_editor}) {
      if (page_index(editor) == wxNOT_FOUND || editor->apply(candidate, &rule_error)) continue;
      mark(editor);
      if (reason.empty()) reason = rule_error;
      valid = false;
    }
    for (std::size_t index = 0; index < marked.size(); ++index) {
      const auto icon = marked[index] ? 0 : wxNOT_FOUND;
      if (pages->GetPageImage(index) != icon) pages->SetPageImage(index, icon);
    }
    return valid;
  }

  bool apply(bool persist) {
    if (!pages->IsEnabled()) return false;
#ifdef __WXGTK__
    if (!settings_theme_inputs_unchanged(store)) {
      error(wx_ui_text("Defaults or themes changed outside the launcher. Reload the connection before continuing."));
      return false;
    }
#endif
    auto candidate = store;
    wxString validation;
    if (!update_candidate(&candidate, validation)) {
      error(validation);
      return false;
    }
    if (apply_runtime) {
      if (persist && !runtime_save) return false;
      const auto reason = apply_runtime(candidate, persist);
      if (!reason.empty()) {
        SetStatusText(wxString::FromUTF8(reason));
        return false;
      }
      if (persist) Destroy();
      else {
        store = std::move(candidate);
        dirty = false;
        title();
        SetStatusText(wx_ui_text("Applied"));
      }
      return true;
    }
    if (!persist) {
      if (!name->GetValue().empty())
        set_explicit_setting_value(&candidate, general_name_setting_key(),
                                   std::string(name->GetValue().utf8_string()));
      const bool connected = selected_kind == "local"
          ? connect_local(candidate, current.value_or(std::filesystem::path{}))
          : connect_remote({current.value_or(std::filesystem::path{}), {},
                            directory.parent_path() / "global.ini",
                            std::make_shared<const SettingsStore>(std::move(candidate))});
      if (!connected) error(wx_ui_text("Could not start the connection."));
      return connected;
    }
#ifdef __WXGTK__
    if (!actions->before_save()) return false;
#endif
    auto path = current;
    std::error_code status;
    if (path && !std::filesystem::exists(*path, status) && !status) path.reset();
    const auto saved = save_candidate(path, name->GetValue().utf8_string(), candidate);
    if (!saved.saved) {
      error(saved.warnings.empty() ? wx_ui_text("Could not save the connection.") :
            wxString::FromUTF8(saved.warnings.front()));
      if (!current) focus_field(name);
      return false;
    }
    current = saved.path;
    reload();
    list->SetFocus();
    return true;
  }

  ConnectionSaveResult save_candidate(const std::optional<std::filesystem::path> &path,
                                      const std::string &label, SettingsStore &candidate) {
    if (!path) {
      // New profiles have no rule groups to retain, including when the
      // user duplicates a profile without opening either rule editor.
      candidate.macro_rules_dirty = !candidate.macro_rules.empty();
      candidate.hyperlink_settings_dirty = candidate.hyperlink_settings_dirty ||
          candidate.hyperlink_settings_configured;
    }
    return selected_kind == "local"
        ? save_local_connection_profile(directory, path, label, candidate)
        : save_remote_connection_profile(directory, path, label, selected_kind, candidate);
  }

#ifdef __WXGTK__
  void attach_list_actions() {
    const auto initial = create_initial_local_terminal_profile(directory);
    actions = std::make_unique<WxConnectionList>(*this, *list, directory, WxConnectionListCallbacks{
        .profiles = [this] { return profiles; },
        .current_path = [this] { return current; },
        .is_dirty = [this] { return dirty; },
        .confirm_discard = [this] { return confirm_discard(); },
        .select_profile = [this](const auto &path) {
          current = path;
          dirty = false;
          refresh_list();
          select(selected_index());
        },
        .refresh_list_preserving_editor = [this] { refresh_list(); },
        .track_external_rename = [this](const auto &path) {
          current = path;
          name->ChangeValue(wxString::FromUTF8(glib_filename(path.stem())));
          title();
        },
        .save_profile = [this] { return apply(true); },
        .duplicate_profile = [this](const std::string &label) {
          auto candidate = store;
          wxString validation;
          if (!update_candidate(&candidate, validation)) {
            error(validation);
            return ConnectionSaveResult{};
          }
          return save_candidate(std::nullopt, label, candidate);
        },
        .replace_default_reference = [this](const auto &from, const auto &to) {
          const auto global_path = directory.parent_path() / "global.ini";
          const auto global = load_global_settings(global_path, 12.0);
          if (application_new_window_connection(global.store) == from &&
              !save_new_window_connection(to, global_path).saved)
            error(wx_ui_text("Failed to save New Window connection"));
        },
        .focus_name = [this] { focus_field(name); },
        .show_error = [this](const wxString &message) { error(message); }});
    reload();
    if (!initial.warnings.empty()) error(wxString::FromUTF8(initial.warnings.front()));
  }
#endif

  void restart_for_language() {
    wxMessageDialog dialog(this, wx_ui_text("Restart to apply display language?"),
                           wx_ui_text("Application settings"), wxYES_NO | wxNO_DEFAULT | wxICON_QUESTION);
    dialog.SetYesNoLabels(wx_ui_text("Restart now"), wx_ui_text("Later"));
    if (dialog.ShowModal() != wxID_YES || !confirm_discard()) return;
    const auto executable = wxStandardPaths::Get().GetExecutablePath().utf8_string();
    const auto root = glib_filename(directory.parent_path());
    const char *args[] = {executable.c_str(), "--launcher", root.c_str(), nullptr};
    if (wxExecute(args, wxEXEC_ASYNC) == 0) error(wx_ui_text("Could not restart the launcher."));
    else Close(true);
  }

  bool open_saved_profile(const std::filesystem::path &path) {
    const auto available = list_connection_profiles(directory);
    if (std::none_of(available.begin(), available.end(), [&path](const ConnectionProfile &profile) {
          return profile.path == path;
        })) return false;
    SettingsStore saved;
    std::string reason;
    const auto global_path = directory.parent_path() / "global.ini";
    if (!load_launcher_store(&saved, global_path, path, &reason)) {
      SetStatusText(wxString::FromUTF8(reason));
      return false;
    }
    if (general_connection_kind(saved) == ConnectionKind::local_shell) {
      if (!connect_local(saved, path)) {
        SetStatusText(wx_ui_text("Could not start the local shell."));
        return false;
      }
    } else if (!connect_remote({path, {}, global_path,
                                std::make_shared<const SettingsStore>(std::move(saved))})) {
      SetStatusText(wx_ui_text("Could not start the connection."));
      return false;
    }
    return true;
  }

public:
  void control_started() { control_available = true; }

  wxString integration_status() const {
    const auto status = desktop ? wxString::FromUTF8(desktop->hotkey_status_text()) :
        wx_ui_text("Hotkey detection: Unavailable");
    return status + "\n" + wx_ui_text(control_available ? "etctl: Available" : "etctl: Unavailable");
  }

  bool open_saved(const std::string &key, bool by_id) {
    for (const auto &profile : list_connection_profiles(directory)) {
      if (!by_id && profile.name == key) return open_saved_profile(profile.path);
      if (by_id) {
        const auto loaded = load_connection_profile(profile.path);
        if (loaded.loaded && general_connection_id(loaded.store) == key)
          return open_saved_profile(profile.path);
      }
    }
    return false;
  }

  LocalLauncher(const std::filesystem::path &root,
      WxLocalProfileOpener start_local,
      std::function<bool(const RemoteConnectionProfile &)> start_remote, WxRuntimeEditor *session)
      : wxFrame(session ? &session->owner : nullptr, wxID_ANY, "elder-terms"),
        directory(root.empty() ? default_connection_directory() : root / "connections"),
        connect_local(std::move(start_local)),
        connect_remote(std::move(start_remote)) {
    auto *main = new wxBoxSizer(wxVERTICAL);
    auto *split = new wxSplitterWindow(this, wxID_ANY, wxDefaultPosition, wxDefaultSize,
                                        wxSP_LIVE_UPDATE | wxSP_3D);
#ifdef __WXGTK__
    list = new WxConnectionRows(split);
#else
    list = new wxListBox(split, wxID_ANY);
#endif
    list->SetName("connection-list");
    pages = new wxNotebook(split, wxID_ANY);
    wxVector<wxBitmapBundle> tab_icons;
    tab_icons.push_back(wxArtProvider::GetBitmapBundle(wxART_ERROR, wxART_MENU));
    pages->SetImages(tab_icons);
#ifdef __WXGTK__
    // Keep long connection tab lists inside the available notebook width.
    gtk_notebook_set_scrollable(GTK_NOTEBOOK(pages->GetHandle()), TRUE);
#endif
    // Scroll one visible panel. Individual fields may be hidden when a
    // selector replaces the text entry or the connection type changes.
    const auto create_panel = [this] {
      auto *viewport = new wxScrolledWindow(pages);
      auto *panel = new wxPanel(viewport);
      panel->SetName("settings-form");
      auto *layout = new wxBoxSizer(wxVERTICAL);
      layout->Add(panel, 1, wxEXPAND);
      viewport->SetSizer(layout);
      viewport->SetScrollRate(FromDIP(12), FromDIP(12));
      return panel;
    };
    auto *general = create_panel();
    auto *local = create_panel();
    auto *ssh = create_panel();
    auto *telnet = create_panel();
    auto *serial = create_panel();
    auto *ftp = create_panel();
    auto *http = create_panel();
    auto *webdav = create_panel();
    auto *smb = create_panel();
    auto *nfs = create_panel();
    auto *sftp = create_panel();
    auto *proxy = create_panel();
    auto *terminal_settings = create_panel();
    auto *appearance = create_panel();
    auto *transfer = create_panel();
    auto *logging = create_panel();
    auto *macros = create_panel();
    auto *links = create_panel();
    auto *form = new wxFlexGridSizer(2, FromDIP(8), FromDIP(8));
    form->AddGrowableCol(1);
    const auto gap = FromDIP(8);
    form->Add(new wxStaticText(general, wxID_ANY, wx_ui_text("Connection name")), 0,
              wxALIGN_CENTER_VERTICAL | wxLEFT, gap);
    name = new wxTextCtrl(general, wxID_ANY);
    name->SetName("connection-name");
    form->Add(name, 1, wxEXPAND | wxRIGHT, gap);
    general->SetSizer(form);
    store = create_settings_store(launcher_connection_definitions());
    connection_kind = new wxChoice(general, wxID_ANY);
    connection_kind->SetName("connection-kind");
    for (const auto &type : connection_types)
      connection_kind->Append(wxString::FromUTF8(setting_choice_label(general_type_setting_key(), type)));
    shared_fields.emplace_back(Field{general_icon_setting_key()});
    add_field(*general, shared_fields.back());
    form->Add(new wxStaticText(general, wxID_ANY, wx_ui_text("Theme")), 0, wxALIGN_CENTER_VERTICAL | wxLEFT, gap);
    theme = new wxChoice(general, wxID_ANY);
    theme->SetName("connection-theme");
    theme->Bind(wxEVT_CHOICE, [this](wxCommandEvent &) { change_theme(); });
    form->Add(theme, 1, wxEXPAND | wxRIGHT, gap);
    form->Add(new wxStaticText(general, wxID_ANY, wx_ui_text("Connection type")), 0,
              wxALIGN_CENTER_VERTICAL | wxLEFT, gap);
    auto *kind_line = new wxBoxSizer(wxHORIZONTAL);
    inherit_kind = new wxButton(general, wxID_ANY, wx_ui_text("Inherit"), wxDefaultPosition,
                                wxDefaultSize, wxBU_EXACTFIT);
    inherit_kind->SetName("inherit-general-type");
    inherit_kind->Bind(wxEVT_BUTTON, [this](wxCommandEvent &) {
      clear_explicit_setting_value(&store, general_type_setting_key());
      selected_kind = setting_string_value_or_default(store, general_type_setting_key(), "local");
      show_kind();
      changed();
    });
    kind_line->Add(connection_kind, 1, wxALIGN_CENTER_VERTICAL);
    kind_line->Add(inherit_kind, 0, wxALIGN_CENTER_VERTICAL | wxLEFT, gap);
    form->Add(kind_line, 1, wxEXPAND | wxRIGHT, gap);
    shared_fields.emplace_back(Field{general_open_connection_hotkey_setting_key()});
    add_field(*general, shared_fields.back());
    auto *local_form = new wxFlexGridSizer(2, gap, gap);
    local_form->AddGrowableCol(1);
    local->SetSizer(local_form);
    for (auto *page : {ssh, telnet, serial, ftp, http, webdav, smb, nfs,
                       sftp, proxy, terminal_settings, appearance, transfer,
                       logging, links}) {
      auto *page_form = new wxFlexGridSizer(2, gap, gap);
      page_form->AddGrowableCol(1);
      page->SetSizer(page_form);
    }
    add_field(*local, command);
    add_field(*local, type);
    for (std::size_t i = 0; i < ssh_fields.size(); ++i)
      add_field(*ssh, ssh_fields[i]);
    for (std::size_t i = 0; i < telnet_fields.size(); ++i)
      add_field(*telnet, telnet_fields[i]);
    for (std::size_t i = 0; i < serial_fields.size(); ++i) {
      // Match mode precedes the device it identifies.
      add_field(*serial, serial_fields[i < 2 ? 1 - i : i]);
#ifdef _WIN32
      if (i == 1) {
        serial->GetSizer()->Add(new wxStaticText(serial, wxID_ANY, wx_ui_text("Detected COM ports")),
                                0, wxLEFT | wxALIGN_CENTER_VERTICAL, gap);
        auto *line = new wxBoxSizer(wxHORIZONTAL);
        serial_ports = new wxChoice(serial, wxID_ANY);
        serial_ports->SetName("serial-port-choice");
        auto *refresh = new wxButton(serial, wxID_ANY, wx_ui_text("Refresh ports"));
        line->Add(serial_ports, 1, wxRIGHT, gap);
        line->Add(refresh);
        serial->GetSizer()->Add(line, 1, wxEXPAND | wxRIGHT, gap);
        serial_ports->Bind(wxEVT_CHOICE, [this](wxCommandEvent &) {
          if (serial_ports->GetSelection() != wxNOT_FOUND)
            serial_fields[0].text->SetValue(serial_ports->GetStringSelection());
        });
        refresh->Bind(wxEVT_BUTTON, [this](wxCommandEvent &) { refresh_serial_ports(); });
        refresh_serial_ports();
      }
#elif defined(__WXGTK__)
      if (i == 2) {
        const auto add = [serial, gap](const wxString &name, wxWindow *control) {
          auto *sizer = serial->GetSizer();
          sizer->Add(new wxStaticText(serial, wxID_ANY, name), 0, wxALIGN_CENTER_VERTICAL | wxLEFT, gap);
          sizer->Add(control, 0, wxEXPAND | wxRIGHT, gap);
        };
        serial_choices = new wxChoice(serial, wxID_ANY);
        serial_choices->SetName("serial-device-choice");
        serial_choices->SetMinSize(wxSize(FromDIP(90), -1));
        add(wx_ui_text("Serial device"), serial_choices);
        const auto metadata = [serial, &add](const char *name) {
          auto *label = new wxStaticText(serial, wxID_ANY, "", wxDefaultPosition, wxDefaultSize,
                                         wxST_ELLIPSIZE_MIDDLE | wxST_NO_AUTORESIZE);
          label->SetMinSize(wxSize(serial->FromDIP(90), -1));
          add(wx_ui_text(name), label);
          return label;
        };
        current_node = metadata("Current device node");
        stable_id = metadata("Stable ID");
        serial_choices->Bind(wxEVT_CHOICE, [this](wxCommandEvent &) {
          const int index = serial_choices->GetSelection();
          if (index == wxNOT_FOUND) return;
          const auto choice = available_devices.at(index);
          serial_fields[0].text->SetValue(wxString::FromUTF8(choice.target_path));
        });
        device_monitor = std::make_unique<SerialDeviceEventMonitor>([this] { update_devices(false); });
      }
#endif
    }
    const auto ordered = wx_editor_entries(store);
    const auto add_ordered = [this, &ordered](wxPanel &page, auto &group) {
      for (const auto *entry : ordered) {
        const auto &key = entry->definition.key;
        if (key.section != group.front().key.section) continue;
        const auto found = std::find_if(group.begin(), group.end(),
            [&](const Field &field) { return field.key.name == key.name; });
        if (found != group.end()) add_field(page, *found);
      }
    };
    add_ordered(*ftp, ftp_fields);
    for (std::size_t i = 0; i < http_fields.size(); ++i)
      add_field(*http, http_fields[i]);
    for (std::size_t i = 0; i < webdav_fields.size(); ++i)
      add_field(*webdav, webdav_fields[i]);
    http_url = add_url_preview(*http, "http");
    webdav_url = add_url_preview(*webdav, "webdav");
    proxy_notice = new wxStaticText(proxy, wxID_ANY, wx_ui_text("SMB over SSH proxy is experimental."));
    add_ordered(*smb, smb_fields);
    add_ordered(*nfs, nfs_fields);
    const auto add_shared = [this](wxPanel &page, const SettingKey &key) {
      shared_fields.emplace_back(Field{key});
      add_field(page, shared_fields.back());
    };
    for (const auto *entry : ordered) {
      const auto &key = entry->definition.key;
      if (key.section == "general") {
        if (key.name == "name" || key.name == "type" || key.name == "connection_id" ||
            key.name == "icon" || key.name == "open_connection" || key.name == "theme") continue;
        shared_fields.emplace_back(Field{key});
        add_field(*general, shared_fields.back());
      } else if (key.section == "terminal") {
        const auto page = wx_setting_page(key);
        add_shared(page == "links" ? *links : page == "appearance" ? *appearance : *terminal_settings, key);
      }
    }
    for (const auto &definition : transfer_setting_definitions())
      add_shared(*transfer, definition.key);
    for (const auto &definition : terminal_log_setting_definitions())
      add_shared(*logging, definition.key);
    for (const auto &definition : ssh_proxy_setting_definitions())
      add_shared(*proxy, definition.key);
    proxy->GetSizer()->AddSpacer(0);
    proxy->GetSizer()->Add(proxy_notice, 0, wxEXPAND);
    for (const auto &definition : sftp_connection_setting_definitions())
      add_shared(*sftp, definition.key);
    macros->SetSizer(new wxBoxSizer(wxVERTICAL));
    macro_editor = new WxLauncherRules(macros, true, [this] { changed(); });
    macros->GetSizer()->Add(macro_editor, 1, wxEXPAND | wxLEFT | wxRIGHT, gap);
    // Link decorations use the label/value grid. The rule list and its
    // own fields need the whole page width, including the label column.
    auto *decorations = links->GetSizer();
    links->SetSizer(new wxBoxSizer(wxVERTICAL), false);
    links->GetSizer()->Add(decorations, 0, wxEXPAND | wxBOTTOM, gap);
    link_editor = new WxLauncherRules(links, false, [this] { changed(); });
    links->GetSizer()->Add(link_editor, 1, wxEXPAND | wxLEFT | wxRIGHT, gap);
    general->GetParent()->FitInside();
    pages->AddPage(general->GetParent(), wx_ui_text("General"));
    tabs = {
        {local, wx_ui_text("Local"), "local"}, {ssh, wx_ui_text("SSH"), "ssh"},
        {telnet, wx_ui_text("TELNET"), "telnet"}, {serial, wx_ui_text("Serial"), "serial"},
        {ftp, wx_ui_text("FTP"), "ftp"}, {http, wx_ui_text("HTTP/HTTPS"), "http"},
        {webdav, wx_ui_text("WebDAV"), "webdav"}, {smb, wx_ui_text("SMB"), "smb"},
        {nfs, wx_ui_text("NFS"), "nfs"}, {sftp, wx_ui_text("SFTP"), "sftp"},
        {proxy, wx_ui_text("SSH proxy"), "ssh_proxy"},
        {terminal_settings, wx_ui_text("Terminal"), "terminal"},
        {appearance, wx_ui_text("Terminal appearance"), "terminal"}, {transfer, wx_ui_text("Transfer"), "terminal"},
        {logging, wx_ui_text("Logging"), "terminal"}, {macros, wx_ui_text("Macro"), "terminal"},
        {links, wx_ui_text("Links"), "terminal"}};
    for (const auto &tab : tabs) {
      tab.panel()->FitInside();
      tab.panel()->Hide();
    }
    split->SetMinimumPaneSize(FromDIP(100));
    if (session) {
      list->Hide();
      split->Initialize(pages);
    } else split->SplitVertically(list, pages, FromDIP(175));
    main->Add(split, 1, wxEXPAND | wxALL, gap);
    auto *buttons = new wxBoxSizer(wxHORIZONTAL);
    auto *create = session ? new wxButton(this, wxID_CANCEL, wx_ui_text("Cancel")) :
        new wxButton(this, wxID_NEW, wx_ui_text("New"));
    buttons->Add(create);
    buttons->AddStretchSpacer();
    save = new wxButton(this, wxID_SAVE, wx_ui_text("Save"));
    open = session ? new wxButton(this, wxID_APPLY, wx_ui_text("Apply")) :
        new wxButton(this, wxID_OPEN, wx_ui_text("Launch"));
    buttons->Add(save);
    buttons->Add(open, 0, wxLEFT, gap);
    main->Add(buttons, 0, wxEXPAND | wxLEFT | wxRIGHT | wxBOTTOM, gap);
    SetSizer(main);
    CreateStatusBar();
    if (session) {
      apply_runtime = std::move(session->apply);
      runtime_save = !session->path.empty();
      store = session->initial;
      const auto label = session->path.empty() ? wx_ui_text("New connection") :
          wxString::FromUTF8(glib_filename(session->path.stem()));
      name->ChangeValue(label);
      name->SetEditable(false);
      list->Append(label);
      list->SetSelection(0);
      selected_kind = setting_string_value_or_default(store, general_type_setting_key(), "local");
      show_kind();
      connection_kind->Disable();
      for (auto *field : fields) show_field(*field);
      update_protocol_controls(store);
      show_themes();
      macro_editor->load(store);
      link_editor->load(store);
      title();
      save->Enable(runtime_save);
      const wxAcceleratorEntry shortcuts[] = {
          {wxACCEL_CTRL, 'S', wxID_SAVE}, {wxACCEL_ALT, 'A', wxID_APPLY},
          {wxACCEL_NORMAL, WXK_ESCAPE, wxID_CANCEL}, {wxACCEL_CTRL, 'I', wxID_FIND}};
      SetAcceleratorTable(wxAcceleratorTable(std::size(shortcuts), shortcuts));
      auto handle = [this](wxCommandEvent &event) {
        switch (event.GetId()) {
          case wxID_CANCEL: Destroy(); break;
          case wxID_SAVE: apply(true); break;
          case wxID_APPLY: apply(false); break;
#ifdef __WXGTK__
          case wxID_FIND: choose_connection_icon(*icon_editor); break;
#endif
          default: event.Skip();
        }
      };
      Bind(wxEVT_MENU, handle);
      Bind(wxEVT_BUTTON, handle);
      SetMinClientSize(FromDIP(wxSize(480, 260)));
      SetClientSize(FromDIP(wxSize(725, 560)));
      CentreOnParent();
      return;
    }
    auto *menu = new wxMenu();
    menu->Append(wxID_NEW, wx_ui_text("New") + "\tCtrl+N");
    menu->Append(wxID_SAVE, wx_ui_text("Save") + "\tCtrl+S");
    menu->Append(wxID_REFRESH, wx_ui_text("Reload") + "\tCtrl+R");
    menu->Append(wxID_OPEN, wx_ui_text("Launch") + "\tF5");
    menu->AppendSeparator();
    const auto name_id = menu->Append(wxID_ANY, wx_ui_text("Connection name") + "\tCtrl+1")->GetId();
    Bind(wxEVT_MENU, [this](wxCommandEvent &) { focus_field(name); }, name_id);
    for (std::size_t index = 0; index < 2; ++index) {
      const auto label = index == 0 ? _("First connection setting\tCtrl+2")
                                    : _("Second connection setting\tCtrl+3");
      const auto id = menu->Append(wxID_ANY, label)->GetId();
      Bind(wxEVT_MENU, [this, index](wxCommandEvent &) { focus_setting(index); }, id);
    }
    const auto kind_id = menu->Append(wxID_ANY, wx_ui_text("Connection type") + "\tCtrl+4")->GetId();
    Bind(wxEVT_MENU, [this](wxCommandEvent &) {
      if (connection_kind->IsEnabled()) {
        pages->SetSelection(0);
        connection_kind->SetFocus();
      }
    }, kind_id);
    menu->AppendSeparator();
    // Make both rule editors reachable even when their tabs are scrolled out
    // of view on a narrow desktop.
    const auto add_page_action = [this, menu](wxWindow *page, const wxString &label) {
      const auto id = menu->Append(wxID_ANY, label)->GetId();
      Bind(wxEVT_MENU, [this, page](wxCommandEvent &) {
        const auto index = page_index(page);
        if (pages->IsEnabled() && index != wxNOT_FOUND) pages->SetSelection(index);
      }, id);
    };
    add_page_action(macros, wx_ui_text("Macro") + "\tCtrl+5");
    add_page_action(links, wx_ui_text("Links") + "\tCtrl+6");
#ifdef __WXGTK__
    const auto icon_id = menu->Append(wxID_ANY, wx_ui_text("Choose icon…") + "\tCtrl+I")->GetId();
    Bind(wxEVT_MENU, [this](wxCommandEvent &) {
      if (pages->IsEnabled()) choose_connection_icon(*icon_editor);
    }, icon_id);
#endif
    menu->Append(wxID_PREFERENCES, wx_ui_text("Application settings"));
    menu->Append(wxID_ABOUT, wx_ui_text("About elder-terms"));
    menu->AppendSeparator();
    menu->Append(wxID_EXIT, _("Quit\tCtrl+Q"));
    auto *bar = new wxMenuBar();
    bar->Append(menu, wx_ui_text("Connections"));
    desktop = create_wx_launcher_desktop(*this, *bar,
        directory.parent_path() / "global.ini",
        [this](const std::filesystem::path &path) { open_saved_profile(path); });
    SetMenuBar(bar);
    SetMinClientSize(FromDIP(wxSize(500, 260)));
    // Match the GTK launcher's initial workspace, with room for localized
    // labels and all the actions in the icon and color rows.
    const auto screen = wxGetClientDisplayRect();
    const auto preferred = FromDIP(wxSize(900, 560));
    SetClientSize(std::min(preferred.x, screen.width), std::min(preferred.y, screen.height));
    auto action = [this](wxCommandEvent &event) {
      switch (event.GetId()) {
        case wxID_NEW:
          if (list->IsEnabled() && confirm_discard()) {
            select(wxNOT_FOUND);
            focus_field(name);
          }
          break;
        case wxID_SAVE: apply(true); break;
        case wxID_OPEN: apply(false); break;
        case wxID_REFRESH: if (confirm_discard()) reload(); break;
        case wxID_PREFERENCES: {
          const auto before = load_application_ui_language_preference(directory.parent_path() / "global.ini");
          WxLauncherGlobalDialog dialog(this, directory.parent_path() / "global.ini",
                                        selected_settings_theme(store));
          if (dialog.ShowModal() == wxID_SAVE) {
            if (desktop) desktop->refresh();
            SettingsStore defaults;
            std::string reason;
            if (!load_launcher_store(&defaults, directory.parent_path() / "global.ini",
                                     std::nullopt, &reason)) error(wxString::FromUTF8(reason));
            else {
              rebase_settings_theme(&store, defaults.theme_context);
              selected_kind = setting_string_value_or_default(store, general_type_setting_key(), "local");
              show_kind();
              for (auto *field : fields)
                if (!field->edited) show_field(*field);
              show_themes();
              update_actions();
              title();
              if (load_application_ui_language_preference(directory.parent_path() / "global.ini") != before)
                restart_for_language();
            }
          }
          break;
        }
        case wxID_ABOUT:
          wxMessageBox(wx_launcher_information(this), wx_ui_text("About elder-terms"), wxOK | wxICON_INFORMATION, this);
          break;
        case wxID_EXIT:
          if (confirm_discard()) Close(true);
          break;
        default: event.Skip(); break;
      }
    };
    Bind(wxEVT_MENU, action);
    Bind(wxEVT_BUTTON, action);
    Bind(wxEVT_CLOSE_WINDOW, [this](wxCloseEvent &event) {
      if (event.CanVeto() && desktop && desktop->hide_on_close()) {
        Hide();
        event.Veto();
        return;
      }
      if (event.CanVeto() && !confirm_discard()) event.Veto();
      else event.Skip();
    });
    list->Bind(wxEVT_LISTBOX, [this](wxCommandEvent &event) {
      if (event.GetSelection() == selected_index()) return;
      if (confirm_discard()) select(event.GetSelection());
      else list->SetSelection(selected_index());
    });
    list->Bind(wxEVT_LISTBOX_DCLICK, [this](wxCommandEvent &) { apply(false); });
    name->Bind(wxEVT_TEXT, [this](wxCommandEvent &) {
      if (!current && list->GetCount() > profiles.size()) {
        list->SetString(profiles.size(), name->GetValue());
        list->SetSelection(profiles.size());
      }
      changed();
    });
    connection_kind->Bind(wxEVT_CHOICE, [this](wxCommandEvent &) {
      const auto selection = connection_kind->GetSelection();
      if (selection == wxNOT_FOUND) return;
      selected_kind = connection_types.at(selection);
      set_explicit_setting_value(&store, general_type_setting_key(), selected_kind);
      show_kind();
      changed();
    });
#ifdef __WXGTK__
    attach_list_actions();
#else
    reload();
#endif
    if (profiles.empty()) focus_field(name);
    else list->SetFocus();
  }

  void show_on_startup() {
    if (!desktop->start_hidden()) Show();
  }
};

wxFrame *create_local_launcher(const std::filesystem::path &root,
    std::function<bool(const SettingsStore &)> connect_local,
    std::function<bool(const RemoteConnectionProfile &)> connect_remote) {
  return create_profile_launcher(root, [connect = std::move(connect_local)](
      const SettingsStore &settings, const std::filesystem::path &) { return connect(settings); },
      std::move(connect_remote));
}

wxFrame *show_runtime_editor(WxRuntimeEditor editor) {
  auto *window = new LocalLauncher({}, {}, {}, &editor);
  window->Show();
  return window;
}

wxFrame *create_profile_launcher(const std::filesystem::path &root, WxLocalProfileOpener connect_local,
    std::function<bool(const RemoteConnectionProfile &)> connect_remote) {
  auto *launcher = new LocalLauncher(root, std::move(connect_local), std::move(connect_remote), nullptr);
  launcher->show_on_startup();
  return launcher;
}

void wx_launcher_control_started(wxFrame &launcher) {
  if (auto *window = dynamic_cast<LocalLauncher *>(&launcher)) window->control_started();
}

wxString wx_launcher_information(wxWindow *parent) {
  auto *window = dynamic_cast<LocalLauncher *>(parent);
  wxString text = wx_ui_text("A terminal application inspired by personal computing in the 1990s.");
#ifdef __WXGTK__
  text += "\n" + wxString::Format(wx_ui_text("Version %s"), application_version());
#endif
  return text + "\n" + (window ? window->integration_status() :
      wxString("Global shortcuts: unavailable\n") + wx_ui_text("etctl: Unavailable"));
}

bool open_wx_launcher_saved_connection(wxFrame &launcher, const std::string &key, bool by_id) {
  auto *profiles = dynamic_cast<LocalLauncher *>(&launcher);
  return profiles && profiles->open_saved(key, by_id);
}

}
