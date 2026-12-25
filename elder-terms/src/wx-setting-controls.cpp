// elder-terms: A terminal application, inspired by personal computing in the 1990s.
// Copyright (c) Kouji Matsui. (@kekyo@mi.kekyo.net)
// Under MIT.
// https://github.com/kekyo/elder-terms/

#include "wx-setting-controls.h"
#include "../../shared/src/settings-widget/settings-presentation.h"
#include <elder-terms/settings/terminal-settings.h>
#include <elder-terms/settings.h>
#include <algorithm>
#include <charconv>
#include <wx/button.h>
#include <wx/choice.h>
#include <wx/clrpicker.h>
#include <wx/filedlg.h>
#include <wx/menu.h>
#include <wx/sizer.h>
#include <wx/textctrl.h>

namespace elder_terms {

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
  if (terminal_key_bindings_conflict(store)) {
    SettingValidationIssue conflict{{}, "Invalid or conflicting terminal key bindings"};
    for (const auto &entry : store.entries) {
      const auto &key = entry.definition.key;
      if (key.section == "terminal" && key.name.ends_with("_key"))
        conflict.fields.push_back(key);
    }
    issues.push_back(std::move(conflict));
  }
  return issues;
}

wxString wx_ui_text(const char *message) {
  return wxString::FromUTF8(g_dgettext("elder-terms", message));
}

wxString wx_setting_label(const SettingKey &key) {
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
};

void sync_wx_setting_controls(wxTextCtrl &text) {
  const auto *controls = dynamic_cast<SettingControls *>(text.GetClientObject());
  if (!controls) return;
  const auto raw = text.GetValue();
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

void add_wx_setting_controls(wxBoxSizer &line, wxTextCtrl &text,
                             const SettingDefinition &definition) {
  const auto &key = definition.key;
  auto *controls = new SettingControls();
  text.SetClientObject(controls);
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
    auto *clear = add_button(line, text, wx_ui_text("Clear"), "-clear");
    clear->Bind(wxEVT_BUTTON, [key, &text](wxCommandEvent &) {
      text.SetValue(key.name == "bell_sound" ? "default" : "");
    });
  }
  text.Bind(wxEVT_TEXT, [&text](wxCommandEvent &event) {
    sync_wx_setting_controls(text);
    event.Skip();
  });
  sync_wx_setting_controls(text);
}

} // namespace elder_terms
