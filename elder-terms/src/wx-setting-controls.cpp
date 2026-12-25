// elder-terms: A terminal application, inspired by personal computing in the 1990s.
// Copyright (c) Kouji Matsui. (@kekyo@mi.kekyo.net)
// Under MIT.
// https://github.com/kekyo/elder-terms/

#include "wx-setting-controls.h"
#include "../../shared/src/settings-widget/settings-presentation.h"
#include "../../shared/src/settings/terminal-shortcuts.h"
#include <elder-terms/settings/terminal-settings.h>
#include <elder-terms/settings.h>
#include <algorithm>
#include <charconv>
#include <map>
#include <string_view>
#include <wx/accel.h>
#include <wx/button.h>
#include <wx/dialog.h>
#include <wx/fontenum.h>
#include <wx/listbox.h>
#include <wx/stattext.h>
#include <wx/choice.h>
#include <wx/clrpicker.h>
#include <wx/filedlg.h>
#include <wx/menu.h>
#include <wx/sizer.h>
#include <wx/textctrl.h>

namespace elder_terms {

// The INI schema groups related storage keys. The editor groups fields by
// task, and a single terminal section is presented on three separate pages.
static const std::map<std::string, std::vector<std::string_view>> field_order{
    {"general", {"ui_language", "startup_mode", "open_application", "new_window", "name",
                 "icon", "theme", "type", "open_connection", "exterior_background", "background",
                 "show_indicators", "indicator_color", "indicator_off_color", "auto_close",
                 "compact_mode", "receive_effect", "show_border", "border_width"}},
    {"serial", {"device_match_mode", "device", "device_usb_serial", "baudrate", "bits",
                "parity", "stop_bit", "flow_control", "carrier_detect"}},
    {"smb", {"address", "version", "port", "netbios_name", "domain", "username",
             "local_directory", "remote_directory", "require_signing", "require_encryption",
             "connect_timeout_seconds", "idle_timeout_seconds"}},
    {"nfs", {"address", "version", "filename_encoding", "export_path", "known_exports",
             "discover_exports", "namespace_path", "known_namespace_paths", "discover_namespace",
             "local_directory", "nfs_port", "mount_port", "require_reserved_port", "uid", "gid",
             "supplementary_gids", "connect_timeout_seconds", "request_timeout_seconds"}},
    {"ftp", {"address", "port", "username", "data_connection_mode", "local_directory",
             "remote_directory", "tls_mode", "tls_min_version", "tls_max_version", "tls_auth_order",
             "tls_compatibility", "certificate_error_action", "ca_file", "tls_cipher_list",
             "tls13_cipher_list"}},
    {"terminal", {"encoding", "backspace_code", "cursor_key_mode", "return_code", "width",
                  "height", "scrollback_lines", "scrollback_compression", "bell_sound", "zoom_in_key",
                  "zoom_out_key", "send_break_key", "accessibility_enabled",
                  "block_copy_trim_trailing_spaces", "ambiguous_width", "docking_enabled",
                  "undock_key", "move_tab_up_key", "move_tab_down_key", "previous_tab_key", "next_tab_key"}},
    {"appearance", {"font_families", "font_size_dip", "font_zoom_mode", "padding_dip",
                    "grid_vertical_alignment", "cursor_shape", "cursor_blink", "background_mode",
                    "cell_background_mode", "background_opacity", "background_tint_color",
                    "background_tint_opacity", "background_image", "background_image_opacity",
                    "background_image_fit", "color_filter", "color_vision", "color_vision_strength",
                    "visual_bell"}},
    {"links", {"regex_link_decoration", "osc8_link_decoration"}}};

std::string wx_setting_page(const SettingKey &key) {
  if (key.section == "terminal") {
    for (auto page : {"appearance", "links"}) {
      const auto &names = field_order.at(page);
      if (std::ranges::find(names, key.name) != names.end()) return page;
    }
  }
  return key.section;
}

std::vector<const SettingEntry *> wx_editor_entries(const SettingsStore &store) {
  std::vector<const SettingEntry *> entries;
  for (const auto &entry : store.entries) entries.push_back(&entry);
  const auto rank = [](const SettingEntry *entry) -> std::size_t {
    const auto &key = entry->definition.key;
    const auto found = field_order.find(wx_setting_page(key));
    if (found == field_order.end()) return 0;
    const auto &names = found->second;
    return std::ranges::find(names, key.name) - names.begin();
  };
  std::ranges::stable_sort(entries, {}, rank);
  return entries;
}

std::string wx_setting_text(const SettingValue &value) {
  if (const auto *text = std::get_if<std::string>(&value)) return *text;
  if (const auto *number = std::get_if<gint64>(&value)) return std::to_string(*number);
  if (const auto *number = std::get_if<gdouble>(&value)) {
    char buffer[48];
    const auto result = std::to_chars(std::begin(buffer), std::end(buffer), *number);
    return std::string(buffer, result.ptr);
  }
  if (const auto *flag = std::get_if<bool>(&value)) return *flag ? "true" : "false";
  std::string lines;
  for (const auto &entry : std::get<std::vector<std::string>>(value)) {
    if (!lines.empty()) lines += '\n';
    lines += entry;
  }
  return lines;
}

bool set_wx_setting_text(SettingsStore *store, const SettingKey &key,
                           const std::string &text) {
  const auto value = setting_value_or_default(*store, key, std::string());
  if (std::holds_alternative<gint64>(value)) {
    gint64 number = 0;
    const auto [end, error] = std::from_chars(text.data(), text.data() + text.size(), number);
    return error == std::errc{} && end == text.data() + text.size() &&
           set_explicit_setting_value(store, key, number);
  }
  if (std::holds_alternative<gdouble>(value)) {
    gdouble number = 0;
    const auto [end, error] = std::from_chars(text.data(), text.data() + text.size(), number);
    return error == std::errc{} && end == text.data() + text.size() &&
           set_explicit_setting_value(store, key, number);
  }
  if (std::holds_alternative<bool>(value))
    return (text == "true" || text == "false") &&
           set_explicit_setting_value(store, key, text == "true");
  if (std::holds_alternative<std::vector<std::string>>(value)) {
    std::vector<std::string> values;
    for (std::size_t start = 0; start < text.size();) {
      const auto end = text.find('\n', start);
      auto item = text.substr(start, end == std::string::npos ? end : end - start);
      if (!item.empty() && item.back() == '\r') item.pop_back();
      if (!item.empty()) values.push_back(std::move(item));
      if (end == std::string::npos) break;
      start = end + 1;
    }
    return set_explicit_setting_value(store, key, values);
  }
  return set_explicit_setting_value(store, key, text);
}

std::vector<SettingValidationIssue> wx_setting_issues(const SettingsStore &store,
                                                      const std::string &kind) {
  std::vector<SettingValidationIssue> issues;
  const auto include = [&](const auto &profile) {
    issues.insert(issues.end(), profile.validation_issues.begin(), profile.validation_issues.end());
  };
  if (kind.empty() || kind == "ftp") include(ftp_connection_settings(store));
  if (kind.empty() || kind == "http") include(http_connection_settings(store));
  if (kind.empty() || kind == "webdav") include(webdav_connection_settings(store));
  if (kind.empty() || kind == "smb") include(smb_connection_settings(store));
  if (kind.empty() || kind == "nfs") include(nfs_connection_settings(store));
  if (kind.empty()) include(ssh_proxy_settings(store));
  else if (kind != "local" && kind != "serial") include(ssh_proxy_connection_settings(store));
  if (kind.empty() || kind == "local" || kind == "serial" || kind == "telnet" || kind == "ssh") {
    const auto bindings = terminal_key_bindings(store);
    SettingValidationIssue conflict{{}, "Invalid or conflicting terminal key bindings"};
    for (const auto &action : terminal_shortcuts) {
      const auto &key = bindings.*action.binding;
      if (!key) continue;
      const auto duplicate = std::any_of(terminal_shortcuts.begin(), terminal_shortcuts.end(),
          [&](const auto &other) {
            const auto &assigned = bindings.*other.binding;
            return &action != &other && assigned && key_bindings_equal(*key, *assigned);
          });
      if (duplicate) conflict.fields.push_back(action.key());
    }
    if (!conflict.fields.empty()) issues.push_back(std::move(conflict));
  }
  return issues;
}

wxString wx_ui_text(const char *message) {
  return wxString::FromUTF8(g_dgettext("elder-terms", message));
}

wxString wx_setting_label(const SettingKey &key) {
  if (key.section == "ssh_proxy" && key.name == "enabled") return wx_ui_text("Use SSH proxy");
  return wxString::FromUTF8(setting_label(key));
}

static std::vector<std::string> choices_for(const SettingDefinition &definition) {
  const auto &key = definition.key;
  if (std::holds_alternative<bool>(definition.default_value)) return {"true", "false"};
  if (key.name == "receive_effect" || key.name == "visual_bell")
    return {"disabled", "weak", "medium", "strong"};
  if (key.name == "tls_min_version") return {"1.0", "1.1", "1.2", "1.3"};
  if (key.name == "tls_max_version") return {"default", "1.0", "1.1", "1.2", "1.3"};
  if (key.name == "ca_file") return {};
  if (key.section == "serial" && key.name == "bits") return {"5", "6", "7", "8"};
  if (key.section == "serial" && key.name == "stop_bit") return {"1", "2"};
  if (key.section == "nfs" && key.name == "version") return {"2", "3", "4.0"};
  if (key.section == "terminal" && key.name == "encoding") return terminal_encoding_choices();
  return labeled_setting_choices(key);
}

static wxString choice_label(const SettingKey &key, const std::string &value) {
  if (value == "true" || value == "false")
    return wxString::FromUTF8(settings_ui_text(value == "true" ?
        SettingsUiText::enabled : SettingsUiText::disabled));
  return wxString::FromUTF8(setting_choice_label(key, value));
}

struct SettingControls final : public wxClientData {
  std::vector<std::string> values;
  wxChoice *choice = nullptr;
  wxColourPickerCtrl *color = nullptr;
  wxChoice *mode = nullptr;
  wxButton *browse = nullptr;
};

bool wx_setting_input_complete(const wxTextCtrl &text) {
  const auto *controls = dynamic_cast<SettingControls *>(text.GetClientObject());
  return !controls || !controls->mode || controls->mode->GetSelection() != 1 || !text.IsEmpty();
}

static void enable_custom_value(const SettingControls &controls, wxTextCtrl &text) {
  if (!controls.mode) return;
  const bool editable = controls.mode->IsThisEnabled() && controls.mode->GetSelection() == 1;
  text.Enable(editable);
  if (controls.browse) controls.browse->Enable(editable);
}

void enable_wx_setting_row(wxTextCtrl &text, bool active) {
  const auto *controls = dynamic_cast<SettingControls *>(text.GetClientObject());
  for (auto *item : text.GetContainingSizer()->GetChildren()) {
    auto *control = item->GetWindow();
    if (!control || (controls && controls->mode &&
        (control == &text || control == controls->browse))) continue;
    control->Enable(active);
  }
  if (controls) enable_custom_value(*controls, text);
}

void sync_wx_setting_controls(wxTextCtrl &text, bool loaded) {
  const auto *controls = dynamic_cast<SettingControls *>(text.GetClientObject());
  if (!controls) return;
  const auto raw = text.GetValue();
  if (controls->mode) {
    if (loaded || !raw.empty()) controls->mode->SetSelection(raw.empty() ? 0 : 1);
    enable_custom_value(*controls, text);
  }
  if (controls->choice) {
    const auto &values = controls->values;
    const auto found = std::find(values.begin(), values.end(), raw.utf8_string());
    const bool unknown = found == values.end();
    controls->choice->SetSelection(unknown ? wxNOT_FOUND : static_cast<int>(found - values.begin()));
    // Keep malformed values visible and correctable, including settings
    // supplied by a different platform.
    if (text.IsShown() != unknown) {
      text.Show(unknown);
      if (text.GetParent()->IsShownOnScreen()) text.GetParent()->Layout();
    }
    controls->choice->SetToolTip(text.GetToolTipText());
  }
  if (controls->color) {
    const wxColour value = raw.size() == 7 && raw[0] == '#' ? wxColour(raw) : wxNullColour;
    controls->color->SetColour(value.IsOk() ? value : *wxBLACK);
  }
}

static wxButton *add_button(wxBoxSizer &line, wxTextCtrl &text, const wxString &label,
                             const wxString &suffix) {
  auto *button = new wxButton(text.GetParent(), wxID_ANY, label, wxDefaultPosition,
                              wxDefaultSize, wxBU_EXACTFIT);
  button->SetName(text.GetName() + suffix);
  line.Add(button, 0, wxALIGN_CENTER_VERTICAL | wxLEFT, text.FromDIP(4));
  return button;
}

static wxString shortcut_key(const wxKeyEvent &event) {
#ifdef __WXGTK__
  // wxGTK exposes the GDK keyval, including layout-specific punctuation.
  if (const auto *name = gdk_keyval_name(gdk_keyval_to_lower(event.GetRawKeyCode())))
    return wxString::FromUTF8(name);
#endif
  switch (event.GetKeyCode()) {
    case '+': return "plus";
    case '-': return "minus";
    case '=': return "equal";
    default: return wxAcceleratorEntry(wxACCEL_NORMAL, event.GetKeyCode(), wxID_ANY).ToRawString();
  }
}

static void capture_shortcut(wxTextCtrl &text, const SettingKey &key) {
  wxDialog dialog(&text, wxID_ANY, wx_setting_label(key));
  auto *layout = new wxBoxSizer(wxVERTICAL);
  const auto gap = dialog.FromDIP(12);
  const auto prompt = wx_ui_text("Press a key combination");
  auto *display = new wxStaticText(&dialog, wxID_ANY, prompt, wxDefaultPosition,
      wxSize(dialog.FromDIP(290), -1), wxALIGN_CENTRE_HORIZONTAL);
  display->SetName("shortcut-modifiers");
  layout->Add(display, 1, wxALL | wxEXPAND, gap);
  auto *cancel = new wxButton(&dialog, wxID_CANCEL);
  layout->Add(cancel, 0, wxBOTTOM | wxALIGN_CENTER, gap);
  dialog.SetSizerAndFit(layout);
  wxString binding;
  const auto update = [&](wxKeyEvent &event) {
    const bool down = event.GetEventType() == wxEVT_CHAR_HOOK;
    const int key = event.GetKeyCode();
    const bool super = key == WXK_WINDOWS_LEFT || key == WXK_WINDOWS_RIGHT;
    wxString keys;
    if (key == WXK_CONTROL ? down : event.ControlDown()) keys += "ctrl+";
    if (key == WXK_SHIFT ? down : event.ShiftDown()) keys += "shift+";
    if (key == WXK_ALT ? down : event.AltDown()) keys += "alt+";
    if (super ? down : event.MetaDown()) keys += "super+";
    if (!down || super || key == WXK_CONTROL || key == WXK_SHIFT || key == WXK_ALT) {
      display->SetLabelText(keys.empty() ? prompt : keys);
      return;
    }
    const auto name = shortcut_key(event);
    if (name.empty()) return;
    binding = keys + name;
    dialog.EndModal(wxID_OK);
  };
  dialog.Bind(wxEVT_CHAR_HOOK, update);
  cancel->Bind(wxEVT_KEY_UP, update);
  if (dialog.ShowModal() == wxID_OK) text.SetValue(binding);
}

static void edit_fonts(wxTextCtrl &text) {
  wxDialog dialog(&text, wxID_ANY, wx_ui_text("Specify fonts"), wxDefaultPosition,
                  wxDefaultSize, wxDEFAULT_DIALOG_STYLE | wxRESIZE_BORDER);
  const auto gap = dialog.FromDIP(8);
  auto *layout = new wxBoxSizer(wxVERTICAL);
  auto *rows = new wxListBox(&dialog, wxID_ANY, wxDefaultPosition, dialog.FromDIP(wxSize(400, 155)));
  rows->SetName("font-families");
  for (int i = 0; i < text.GetNumberOfLines(); ++i)
    if (!text.GetLineText(i).empty()) rows->Append(text.GetLineText(i));
  layout->Add(rows, 1, wxALL | wxEXPAND, gap);
  auto names = wxFontEnumerator::GetFacenames();
  names.Sort();
  auto *installed = new wxChoice(&dialog, wxID_ANY, wxDefaultPosition, wxDefaultSize, names);
  installed->SetName("installed-fonts");
  layout->Add(installed, 0, wxLEFT | wxRIGHT | wxEXPAND, gap);
  auto *actions = new wxBoxSizer(wxHORIZONTAL);
  const auto button = [&](const char *name, const char *label) {
    auto *control = new wxButton(&dialog, wxID_ANY, wx_ui_text(label));
    control->SetName("font-" + wxString::FromUTF8(name));
    actions->Add(control, 0, wxLEFT, gap);
    return control;
  };
  auto *add = button("add", "Add");
  auto *remove = button("remove", "Remove");
  auto *up = button("up", "Move up");
  auto *down = button("down", "Move down");
  layout->Add(actions, 0, wxTOP | wxRIGHT, gap);
  layout->Add(dialog.CreateSeparatedButtonSizer(wxOK | wxCANCEL), 0, wxALL | wxEXPAND, gap);
  const auto select = [&](int row) {
    rows->SetSelection(row);
    installed->SetSelection(row == wxNOT_FOUND ? wxNOT_FOUND : installed->FindString(rows->GetString(row)));
    remove->Enable(row != wxNOT_FOUND);
    up->Enable(row > 0);
    down->Enable(row != wxNOT_FOUND && row + 1 < static_cast<int>(rows->GetCount()));
  };
  rows->Bind(wxEVT_LISTBOX, [&](wxCommandEvent &event) { select(event.GetSelection()); });
  installed->Bind(wxEVT_CHOICE, [&](wxCommandEvent &) {
    const int row = rows->GetSelection();
    if (row != wxNOT_FOUND) rows->SetString(row, installed->GetStringSelection());
    else select(rows->Append(installed->GetStringSelection()));
  });
  add->Bind(wxEVT_BUTTON, [&](wxCommandEvent &) {
    const auto name = installed->GetStringSelection();
    select(rows->Append(name.empty() ? wxString("Monospace") : name));
    installed->SetFocus();
  });
  remove->Bind(wxEVT_BUTTON, [&](wxCommandEvent &) {
    const int row = rows->GetSelection();
    if (row == wxNOT_FOUND) return;
    rows->Delete(row);
    select(std::min(row, static_cast<int>(rows->GetCount()) - 1));
  });
  const auto move = [&](int delta) {
    const int row = rows->GetSelection();
    const int next = row + delta;
    if (row == wxNOT_FOUND || next < 0 || next >= static_cast<int>(rows->GetCount())) return;
    const auto family = rows->GetString(row);
    rows->SetString(row, rows->GetString(next));
    rows->SetString(next, family);
    select(next);
  };
  up->Bind(wxEVT_BUTTON, [&](wxCommandEvent &) { move(-1); });
  down->Bind(wxEVT_BUTTON, [&](wxCommandEvent &) { move(1); });
  select(rows->IsEmpty() ? wxNOT_FOUND : 0);
  dialog.SetSizerAndFit(layout);
  if (dialog.ShowModal() == wxID_OK) text.SetValue(wxJoin(rows->GetStrings(), '\n', '\0'));
}

void add_wx_setting_controls(wxBoxSizer &line, wxTextCtrl &text,
                             const SettingDefinition &definition) {
  const auto &key = definition.key;
  auto *controls = new SettingControls();
  text.SetClientObject(controls);
  if ((key.section == "terminal" && key.name.ends_with("_key")) ||
      (key.section == "general" && (key.name == "open_connection" || key.name == "open_application"))) {
    auto *record = add_button(line, text, wxString::FromUTF8("…"), "-record");
    record->SetToolTip(wx_ui_text("Press a key combination"));
    record->Bind(wxEVT_BUTTON, [&text, key](wxCommandEvent &) { capture_shortcut(text, key); });
    auto *clear = add_button(line, text, wxString::FromUTF8("×"), "-clear");
    clear->SetToolTip(wx_ui_text("Clear key binding"));
    clear->Bind(wxEVT_BUTTON, [&text](wxCommandEvent &) { text.SetValue(""); });
  }
  if (key.section == "terminal" && key.name == "font_families") {
    auto *edit = add_button(line, text, wx_ui_text("Specify fonts"), "-edit");
    edit->Bind(wxEVT_BUTTON, [&text](wxCommandEvent &) { edit_fonts(text); });
  }
  if (key.name == "ca_file" || key.name == "tls_cipher_list" || key.name == "tls13_cipher_list") {
    auto *mode = new wxChoice(text.GetParent(), wxID_ANY);
    controls->mode = mode;
    mode->SetName(text.GetName() + "-mode");
    mode->Append(wx_ui_text(key.name == "ca_file" ? "System CA certificates" : "Library default"));
    mode->Append(wx_ui_text("Custom"));
    mode->Bind(wxEVT_CHOICE, [&text, mode](wxCommandEvent &) {
      const bool custom = mode->GetSelection() == 1;
      text.SetValue(custom ? text.GetValue() : wxString());
      if (custom && text.IsShownOnScreen()) text.SetFocus();
    });
    line.Add(mode, 0, wxLEFT | wxALIGN_CENTER_VERTICAL, text.FromDIP(4));
  }
  controls->values = choices_for(definition);
  if (!controls->values.empty()) {
    const bool editable = (key.section == "terminal" && key.name == "encoding") ||
        key.section == "ftp" || key.section == "http" ||
        key.section == "webdav" || key.section == "smb" || key.section == "nfs";
    if (editable) {
      // Keep manual protocol values editable, including invalid values from a file.
      auto *button = add_button(line, text, wxString::FromUTF8("▾"), "-choices");
      button->SetToolTip(wx_setting_label(key) + " (Alt+Down)");
      button->SetCanFocus(false);
      const auto popup = [key, &text, controls, button] {
        wxMenu menu;
        for (const auto &value : controls->values) {
          auto *item = menu.AppendRadioItem(wxID_ANY, choice_label(key, value));
          item->Check(text.GetValue() == wxString::FromUTF8(value));
          menu.Bind(wxEVT_MENU, [value, &text](wxCommandEvent &) {
            text.SetValue(wxString::FromUTF8(value));
          }, item->GetId());
        }
        button->PopupMenu(&menu);
      };
      button->Bind(wxEVT_BUTTON, [popup](wxCommandEvent &) { popup(); });
      text.Bind(wxEVT_KEY_DOWN, [popup](wxKeyEvent &event) {
        if (event.AltDown() && event.GetKeyCode() == WXK_DOWN) popup();
        else event.Skip();
      });
    } else {
      auto *choice = new wxChoice(text.GetParent(), wxID_ANY);
      controls->choice = choice;
      choice->SetName(text.GetName() + "-choice");
      for (const auto &value : controls->values) choice->Append(choice_label(key, value));
      choice->SetMinSize(wxSize(text.FromDIP(90), -1));
      line.Add(choice, 1, wxALIGN_CENTER_VERTICAL);
      choice->Bind(wxEVT_CHOICE, [controls, &text](wxCommandEvent &) {
        const auto index = controls->choice->GetSelection();
        if (index != wxNOT_FOUND)
          text.SetValue(wxString::FromUTF8(controls->values.at(index)));
      });
    }
  }
  if ((key.section == "general" && (key.name == "exterior_background" ||
       key.name == "background" || key.name == "indicator_color" ||
       key.name == "indicator_off_color")) || key.name == "background_tint_color") {
    auto *color = new wxColourPickerCtrl(text.GetParent(), wxID_ANY);
    controls->color = color;
    color->SetMinSize(wxSize(text.FromDIP(44), -1));
    color->SetName(text.GetName() + "-color");
    line.Add(color, 0, wxALIGN_CENTER_VERTICAL | wxLEFT, text.FromDIP(4));
    color->Bind(wxEVT_COLOURPICKER_CHANGED, [&text](wxColourPickerEvent &event) {
      text.SetValue(event.GetColour().GetAsString(wxC2S_HTML_SYNTAX));
    });
    if (key.section == "general") {
      const bool indicator = key.name.starts_with("indicator");
      auto *reset = add_button(line, text, wxString::FromUTF8(settings_ui_text(
          indicator ? SettingsUiText::default_color : SettingsUiText::no_color)), "-clear");
      reset->Bind(wxEVT_BUTTON, [indicator, &text](wxCommandEvent &) {
        text.SetValue(indicator ? "default" : "none");
      });
    }
  }
  if (key.name == "ca_file" || key.name == "background_image" || key.name == "bell_sound") {
    auto *browse = add_button(line, text, wxString::FromUTF8("…"), "-browse");
    controls->browse = browse;
    browse->SetToolTip(wxString::FromUTF8(settings_ui_text(SettingsUiText::select_file)));
    browse->Bind(wxEVT_BUTTON, [key, &text](wxCommandEvent &) {
      const auto pattern = key.name == "bell_sound" ? _("Sounds|*.oga;*.ogg;*.wav") :
          key.name == "background_image" ? _("Images|*.png;*.jpg;*.jpeg") :
          _("Certificates|*.pem;*.crt;*.cer");
      wxFileDialog dialog(&text, wx_setting_label(key), "", "", pattern + _("|All files|*"),
                          wxFD_OPEN | wxFD_FILE_MUST_EXIST);
      if (text.GetValue() != "default" && !text.GetValue().empty()) dialog.SetPath(text.GetValue());
      if (dialog.ShowModal() == wxID_OK) text.SetValue(dialog.GetPath());
    });
    if (!controls->mode) {
      auto *clear = add_button(line, text, key.name == "bell_sound" ?
          wx_ui_text("Reset") : wx_ui_text("Clear image"), "-clear");
      clear->Bind(wxEVT_BUTTON, [key, &text](wxCommandEvent &) {
        text.SetValue(key.name == "bell_sound" ? "default" : "");
      });
    }
  }
  text.Bind(wxEVT_TEXT, [&text](wxCommandEvent &event) {
    sync_wx_setting_controls(text, false);
    event.Skip();
  });
  sync_wx_setting_controls(text);
}

} // namespace elder_terms
