// elder-terms: A terminal application, inspired by personal computing in the 1990s.
// Copyright (c) Kouji Matsui. (@kekyo@mi.kekyo.net)
// Under MIT.
// https://github.com/kekyo/elder-terms/

#include "wx-launcher-global.h"
#include "connection-catalog.h"
#include "../../shared/src/settings/settings-path.h"

#include <elder-terms/settings/application-settings.h>
#include <elder-terms/settings/general-settings.h>
#include <elder-terms/settings/log-settings.h>
#include <elder-terms/settings/sftp-settings.h>
#include <elder-terms/settings/ssh-proxy-settings.h>
#include <elder-terms/settings/terminal-settings.h>
#include <elder-terms/settings/transfer-settings.h>

#include <charconv>
#include <algorithm>
#include <iterator>
#include <memory>
#include <wx/button.h>
#include <wx/notebook.h>
#include <wx/scrolwin.h>
#include <wx/sizer.h>
#include <wx/stattext.h>
#include <wx/textctrl.h>

namespace elder_terms {

struct GlobalField {
  SettingKey key;
  wxTextCtrl *text;
  bool edited = false;
};

static std::vector<SettingDefinition> global_definitions() {
  auto definitions = application_setting_definitions();
  const auto append = [&definitions](std::vector<SettingDefinition> entries) {
    definitions.insert(definitions.end(), std::make_move_iterator(entries.begin()),
                       std::make_move_iterator(entries.end()));
  };
  append(general_setting_definitions("elder-terms"));
  append(terminal_setting_definitions(default_terminal_display_settings(14)));
  append(transfer_setting_definitions());
  append(terminal_log_setting_definitions());
  append(ssh_proxy_setting_definitions());
  append(sftp_connection_setting_definitions());
  return definitions;
}

static std::string field_text(const SettingValue &value) {
  if (const auto *text = std::get_if<std::string>(&value)) return *text;
  if (const auto *number = std::get_if<gint64>(&value)) return std::to_string(*number);
  if (const auto *number = std::get_if<gdouble>(&value)) return std::to_string(*number);
  if (const auto *flag = std::get_if<bool>(&value)) return *flag ? "true" : "false";
  std::string lines;
  for (const auto &entry : std::get<std::vector<std::string>>(value)) {
    if (!lines.empty()) lines += '\n';
    lines += entry;
  }
  return lines;
}

static bool set_text_value(SettingsStore *store, const SettingKey &key,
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

WxLauncherGlobalDialog::WxLauncherGlobalDialog(
    wxWindow *parent, const std::filesystem::path &path)
    : wxDialog(parent, wxID_ANY, _("Application settings"), wxDefaultPosition,
               wxSize(FromDIP(760), FromDIP(520)), wxDEFAULT_DIALOG_STYLE | wxRESIZE_BORDER) {
  auto draft = std::make_shared<SettingsStore>(create_settings_store(global_definitions()));
  auto fields = std::make_shared<std::vector<GlobalField>>();
  auto *main = new wxBoxSizer(wxVERTICAL);
  auto *pages = new wxNotebook(this, wxID_ANY);
  const auto gap = FromDIP(8);
  const auto add_page = [pages, gap](const wxString &title) {
    auto *page = new wxScrolledWindow(pages);
    auto *form = new wxFlexGridSizer(2, gap, gap);
    form->AddGrowableCol(1);
    page->SetSizer(form);
    page->SetScrollRate(0, gap);
    pages->AddPage(page, title);
    return page;
  };
  auto *application = add_page(_("Application"));
  auto *terminal = add_page(_("Terminal"));
  auto *transfer = add_page(_("Transfer"));
  auto *logging = add_page(_("Logging"));
  auto *proxy = add_page(_("SSH proxy"));
  auto *sftp = add_page(_("SFTP"));
  GError *load_error = nullptr;
  auto file = std::unique_ptr<GKeyFile, decltype(&g_key_file_unref)>(
      g_key_file_new(), g_key_file_unref);
  if (g_key_file_load_from_file(file.get(), glib_filename(path).c_str(),
                                G_KEY_FILE_NONE, &load_error)) {
    std::vector<std::string> warnings;
    load_settings_store_from_key_file(draft.get(), file.get(), &warnings);
  } else if (!g_error_matches(load_error, G_FILE_ERROR, G_FILE_ERROR_NOENT)) {
    auto *error = new wxStaticText(this, wxID_ANY, wxString::FromUTF8(
        load_error && load_error->message ? load_error->message : "Cannot open global.ini"));
    main->Add(error, 0, wxALL, gap);
    pages->Disable();
  }
  g_clear_error(&load_error);
  fields->reserve(draft->entries.size());
  for (const auto &entry : draft->entries) {
    const auto &key = entry.definition.key;
    if (key.section == "general" &&
        (key.name == "name" || key.name == "type" || key.name == "connection_id"))
      continue;
    auto *page = key.section == "general" ? application :
        key.section == "terminal" ? terminal :
        key.section == "transfer" ? transfer :
        key.section == "log" ? logging :
        key.section == "ssh_proxy" ? proxy :
        key.section == "sftp" ? sftp : nullptr;
    if (!page) continue;
    auto label = key.name;
    std::replace(label.begin(), label.end(), '_', ' ');
    auto *form = page->GetSizer();
    form->Add(new wxStaticText(page, wxID_ANY, wxString::FromUTF8(label)),
              0, wxALIGN_CENTER_VERTICAL | wxLEFT, gap);
    auto *line = new wxBoxSizer(wxHORIZONTAL);
    const bool multiple = std::holds_alternative<std::vector<std::string>>(entry.value);
    auto *text = new wxTextCtrl(page, wxID_ANY, "", wxDefaultPosition, wxDefaultSize,
                                multiple ? wxTE_MULTILINE : 0);
    text->SetName(wxString::FromUTF8("global-" + key.section + "-" + key.name));
    text->ChangeValue(wxString::FromUTF8(entry.invalid_raw_value
        ? *entry.invalid_raw_value : field_text(entry.value)));
    auto *clear = new wxButton(page, wxID_ANY, _("Default"));
    line->Add(text, 1);
    line->Add(clear, 0, wxLEFT, gap);
    form->Add(line, 1, wxEXPAND | wxRIGHT, gap);
    fields->push_back({key, text, false});
    const auto index = fields->size() - 1;
    text->Bind(wxEVT_TEXT, [fields, index](wxCommandEvent &) {
      (*fields)[index].edited = true;
    });
    clear->Bind(wxEVT_BUTTON, [draft, fields, index](wxCommandEvent &) {
      auto &field = (*fields)[index];
      clear_explicit_setting_value(draft.get(), field.key);
      field.text->ChangeValue(wxString::FromUTF8(field_text(
          setting_value_or_default(*draft, field.key, std::string()))));
      field.edited = false;
    });
  }
  for (auto *page : {application, terminal, transfer, logging, proxy, sftp})
    page->FitInside();
  main->Add(pages, 1, wxEXPAND | wxALL, gap);
  auto *status = new wxStaticText(this, wxID_ANY, "");
  main->Add(status, 0, wxLEFT | wxRIGHT, gap);
  auto *buttons = new wxStdDialogButtonSizer();
  auto *save = new wxButton(this, wxID_SAVE);
  auto *cancel = new wxButton(this, wxID_CANCEL);
  buttons->AddButton(save);
  buttons->AddButton(cancel);
  buttons->Realize();
  main->Add(buttons, 0, wxALIGN_RIGHT | wxALL, gap);
  SetSizer(main);
  save->Bind(wxEVT_BUTTON, [this, path, draft, fields, status, pages](wxCommandEvent &) {
    if (!pages->IsEnabled()) return;
    for (const auto &field : *fields) {
      if (!field.edited) continue;
      if (!set_text_value(draft.get(), field.key, field.text->GetValue().utf8_string())) {
        status->SetLabel(wxString::FromUTF8("Invalid [" + field.key.section +
            "] " + field.key.name));
        field.text->SetFocus();
        return;
      }
    }
    const auto saved = save_global_settings_profile(path, *draft);
    if (!saved.saved) {
      status->SetLabel(saved.warnings.empty() ? _("Could not save global.ini") :
          wxString::FromUTF8(saved.warnings.front()));
      return;
    }
    EndModal(wxID_SAVE);
  });
}

} // namespace elder_terms
