// elder-terms: A terminal application, inspired by personal computing in the 1990s.
// Copyright (c) Kouji Matsui. (@kekyo@mi.kekyo.net)
// Under MIT.
// https://github.com/kekyo/elder-terms/

#include "wx-launcher-global.h"
#include "wx-local-launcher.h"
#include "connection-catalog.h"
#include "wx-setting-controls.h"
#include "../../shared/src/settings/settings-path.h"

#include <elder-terms/settings.h>

#include <algorithm>
#include <iterator>
#include <map>
#include <memory>
#include <wx/button.h>
#include <wx/bookctrl.h>
#include <wx/choice.h>
#include <wx/listbox.h>
#include <wx/notebook.h>
#include <wx/panel.h>
#include <wx/scrolwin.h>
#include <wx/simplebook.h>
#include <wx/sizer.h>
#include <wx/stattext.h>
#include <wx/textctrl.h>

namespace elder_terms {

struct GlobalField {
  SettingKey key;
  wxTextCtrl *text;
  bool edited = false;
};

struct ThemeEditorState {
  SettingsThemeCatalog catalog;
  SettingsStore *global = nullptr;
  std::filesystem::path connection_directory;
  std::string current_draft_theme_id;
  wxListBox *list = nullptr;
  wxTextCtrl *name = nullptr;
  wxStaticText *preview_header = nullptr;
  wxStaticText *preview_body = nullptr;
  wxStaticText *references = nullptr;
  wxStaticText *status = nullptr;
  wxButton *duplicate = nullptr;
  wxButton *remove = nullptr;
  wxSimplebook *pages = nullptr;
  wxChoice *category = nullptr;
  wxScrolledWindow *scroll = nullptr;
  std::vector<GlobalField> fields;
  int selected = wxNOT_FOUND;
  bool synchronizing = false;
  bool edited = false;
  std::function<void()> changed;
};

std::vector<SettingDefinition> launcher_connection_definitions() {
  std::vector<SettingDefinition> definitions;
  const auto append = [&definitions](std::vector<SettingDefinition> values) {
    definitions.insert(definitions.end(),
                       std::make_move_iterator(values.begin()),
                       std::make_move_iterator(values.end()));
  };
  append(ssh_connection_setting_definitions());
  append(telnet_connection_setting_definitions());
  append(serial_connection_setting_definitions());
  append(ftp_connection_setting_definitions());
  append(http_connection_setting_definitions());
  append(webdav_connection_setting_definitions());
  append(smb_connection_setting_definitions());
  append(nfs_connection_setting_definitions());
  append(local_shell_connection_setting_definitions());
  append(general_setting_definitions("elder-terms"));
  definitions.push_back({.key = general_theme_setting_key(), .default_value = std::string(),
                         .retain_invalid = true});
  append(terminal_setting_definitions(default_terminal_display_settings(12)));
  append(transfer_setting_definitions());
  append(terminal_log_setting_definitions());
  append(ssh_proxy_setting_definitions());
  append(sftp_connection_setting_definitions());
  return definitions;
}

static std::vector<std::string> theme_references(
    const ThemeEditorState &state, const std::string &id) {
  std::vector<std::string> names;
  for (const auto &profile : list_connection_profiles(state.connection_directory)) {
    auto file = std::unique_ptr<GKeyFile, decltype(&g_key_file_unref)>(
        g_key_file_new(), g_key_file_unref);
    if (!g_key_file_load_from_file(file.get(), glib_filename(profile.path).c_str(),
                                   G_KEY_FILE_NONE, nullptr)) continue;
    auto theme = std::unique_ptr<gchar, decltype(&g_free)>(
        g_key_file_get_string(file.get(), "general", "theme", nullptr), g_free);
    if (theme && id == theme.get()) names.push_back(profile.name);
  }
  if (state.current_draft_theme_id == id)
    names.push_back(wx_ui_text("Current connection draft").utf8_string());
  return names;
}

static bool apply_theme_fields(ThemeEditorState *state) {
  if (state->selected == wxNOT_FOUND) return true;
  auto &theme = state->catalog.themes.at(state->selected);
  for (auto &field : state->fields) {
    if (!field.edited) continue;
    if (!wx_setting_input_complete(*field.text) || !set_wx_setting_text(&theme.store, field.key,
                        field.text->GetValue().utf8_string())) {
      state->status->SetLabel(wxString::FromUTF8(
          "Invalid [" + field.key.section + "] " + field.key.name));
      field.text->SetFocus();
      return false;
    }
    field.edited = false;
  }
  return true;
}

static void preview_theme_colors(ThemeEditorState &state) {
  for (const auto &field : state.fields) {
    if (field.key.section != "general") continue;
    const auto header = field.key.name == "exterior_background";
    if (!header && field.key.name != "background") continue;
    const auto fallback = header ? RgbColor{64, 64, 64} : RgbColor{0, 0, 0};
    const auto rgb = parse_rgb_color(field.text->GetValue().utf8_string()).value_or(fallback);
    auto *swatch = header ? state.preview_header : state.preview_body;
    swatch->SetBackgroundColour(wxColour(rgb.red, rgb.green, rgb.blue));
    swatch->SetForegroundColour(299 * rgb.red + 587 * rgb.green + 114 * rgb.blue > 150000
        ? *wxBLACK : *wxWHITE);
    swatch->Refresh();
  }
}

static void show_theme(ThemeEditorState *state, int index) {
  state->synchronizing = true;
  state->selected = index;
  state->list->SetSelection(index);
  const auto selected = index != wxNOT_FOUND;
  state->name->Enable(selected);
  state->pages->Enable(selected);
  state->category->Enable(selected);
  state->duplicate->Enable(selected);
  state->name->ChangeValue(selected
      ? wxString::FromUTF8(state->catalog.themes.at(index).name) : wxString());
  const auto *theme = selected ? &state->catalog.themes.at(index) : nullptr;
  for (auto &field : state->fields) {
    const auto value = theme
        ? setting_value_or_default(theme->store, field.key, std::string())
        : SettingValue(std::string());
    field.text->ChangeValue(wxString::FromUTF8(wx_setting_text(value)));
    field.edited = false;
    sync_wx_setting_controls(*field.text);
  }
  std::vector<std::string> references;
  if (theme) references = theme_references(*state, theme->id);
  wxString label = references.empty() ? wx_ui_text("No connections use this theme") :
                                      wxString();
  for (const auto &name : references) {
    if (!label.empty()) label += "\n";
    label += wxString::FromUTF8(name);
  }
  state->references->SetLabel(label);
  state->remove->Enable(selected && references.empty());
  preview_theme_colors(*state);
  state->preview_header->Show(selected);
  state->preview_body->Show(selected);
  if (state->name->IsShownOnScreen()) state->name->GetParent()->Layout();
  state->synchronizing = false;
}

static std::string unique_theme_name(const ThemeEditorState &state,
                                     const std::string &base) {
  auto name = base;
  for (unsigned int number = 2;
       std::any_of(state.catalog.themes.begin(), state.catalog.themes.end(),
                   [&name](const SettingsTheme &theme) {
                     return theme.name == name;
                   }); ++number)
    name = base + " " + std::to_string(number);
  return name;
}

static void enable_scrolling_when_sized(wxScrolledWindow &page, int gap) {
  page.Bind(wxEVT_SIZE, [&page, gap, ready = false](wxSizeEvent &event) mutable {
    if (!ready && event.GetSize().x > 1 && event.GetSize().y > 1) {
      ready = true;
      page.SetScrollRate(0, gap);
    }
    event.Skip();
  });
}

static void add_theme(ThemeEditorState *state, bool duplicate) {
  if (!apply_theme_fields(state)) return;
  gchar *created_id = g_uuid_string_random();
  const std::string id(created_id);
  g_free(created_id);
  const auto source = state->selected;
  SettingsTheme theme{
      .id = id,
      .name = unique_theme_name(*state, duplicate && source != wxNOT_FOUND
          ? state->catalog.themes.at(source).name : wx_ui_text("New theme").utf8_string()),
      .store = duplicate && source != wxNOT_FOUND
          ? state->catalog.themes.at(source).store
          : create_theme_settings(*state->global),
  };
  state->catalog.themes.push_back(std::move(theme));
  const auto index = state->list->Append(
      wxString::FromUTF8(state->catalog.themes.back().name));
  show_theme(state, index);
  state->changed();
  if (state->name->IsShownOnScreen()) {
    state->name->SetFocus();
    state->name->SelectAll();
  }
}

static const std::pair<const char *, const char *> editor_pages[] = {
    {"general", "General"}, {"local", "Local"}, {"telnet", "TELNET"}, {"serial", "Serial"},
    {"ssh", "SSH"}, {"sftp", "SFTP"}, {"ftp", "FTP"}, {"webdav", "WebDAV"},
    {"http", "HTTP/HTTPS"}, {"smb", "SMB"}, {"nfs", "NFS"}, {"ssh_proxy", "SSH proxy"},
    {"terminal", "Terminal"}, {"appearance", "Terminal appearance"}, {"transfer", "Transfer"},
    {"log", "Logging"}, {"links", "Links"}};

static wxWindow *create_themes_page(wxNotebook *pages,
                                    const std::shared_ptr<ThemeEditorState> &state,
                                    int gap) {
  auto *page = new wxPanel(pages);
  auto *layout = new wxBoxSizer(wxHORIZONTAL);
  auto *left = new wxBoxSizer(wxVERTICAL);
  state->list = new wxListBox(page, wxID_ANY);
  state->list->SetName("themes-list");
  state->list->Hide();
  state->list->SetMinSize(page->FromDIP(wxSize(180, 180)));
  left->Add(state->list, 1, wxEXPAND);
  auto *actions = new wxBoxSizer(wxHORIZONTAL);
  auto *add = new wxButton(page, wxID_ANY, wx_ui_text("New"));
  add->SetName("themes-new");
  state->duplicate = new wxButton(page, wxID_ANY, wx_ui_text("Duplicate"));
  state->duplicate->SetName("themes-duplicate");
  state->remove = new wxButton(page, wxID_ANY, wx_ui_text("Delete"));
  state->remove->SetName("themes-delete");
  actions->Add(add, 0, wxRIGHT, gap / 2);
  actions->Add(state->duplicate, 0, wxRIGHT, gap / 2);
  actions->Add(state->remove);
  left->Add(actions, 0, wxTOP, gap);
  layout->Add(left, 0, wxEXPAND | wxRIGHT, gap);

  auto *right = new wxBoxSizer(wxVERTICAL);
  state->name = new wxTextCtrl(page, wxID_ANY);
  state->name->SetName("themes-name");
  right->Add(state->name, 0, wxEXPAND | wxBOTTOM, gap);
  const auto swatch = [&](const char *id, const wxString &label, int height) {
    auto *sample = new wxStaticText(page, wxID_ANY, label, wxDefaultPosition,
        wxSize(-1, page->FromDIP(height)), wxALIGN_CENTER | wxST_NO_AUTORESIZE);
    sample->SetName(wxString::FromUTF8(id));
    right->Add(sample, 0, wxEXPAND);
    return sample;
  };
  state->preview_header = swatch("theme-preview-header", wx_ui_text("Theme preview"), 28);
  state->preview_body = swatch("theme-preview-body", "AaBb 0123456789", 48);
  state->references = new wxStaticText(page, wxID_ANY, "");
  state->references->SetName("themes-references");
  state->references->Wrap(page->FromDIP(480));
  right->Add(state->references, 0, wxEXPAND | wxBOTTOM, gap);
  state->status = new wxStaticText(page, wxID_ANY, "");
  right->Add(state->status, 0, wxEXPAND | wxBOTTOM, gap);
  state->category = new wxChoice(page, wxID_ANY);
  right->Add(state->category, 0, wxEXPAND | wxBOTTOM, gap);
  auto *scroll = new wxScrolledWindow(page);
  state->scroll = scroll;
  auto *scroll_layout = new wxBoxSizer(wxVERTICAL);
  state->pages = new wxSimplebook(scroll, wxID_ANY);
  scroll_layout->Add(state->pages, 1, wxEXPAND);
  scroll->SetSizer(scroll_layout);
  enable_scrolling_when_sized(*scroll, gap);
  scroll->Hide();
  right->Add(scroll, 1, wxEXPAND);
  layout->Add(right, 1, wxEXPAND)->SetMinSize(page->FromDIP(wxSize(650, 350)));
  page->SetSizer(layout);

  std::map<std::string, wxPanel *> sections;
  for (const auto &[section, label] : editor_pages) {
    const auto title = wx_ui_text(label);
    auto *tab = new wxPanel(state->pages);
    auto *form = new wxFlexGridSizer(2, gap, gap);
    form->AddGrowableCol(1);
    tab->SetSizer(form);
    state->pages->AddPage(tab, title);
    state->category->Append(title);
    sections.emplace(section, tab);
  }
  const auto definitions = create_theme_settings(*state->global);
  state->fields.reserve(definitions.entries.size());
  for (const auto *item : wx_editor_entries(definitions)) {
    const auto &entry = *item;
    const auto &key = entry.definition.key;
    auto *tab = sections.at(wx_setting_page(key));
    auto *form = tab->GetSizer();
    form->Add(new wxStaticText(tab, wxID_ANY, wx_setting_label(key)),
              0, wxALIGN_CENTER_VERTICAL | wxLEFT, gap);
    auto *line = new wxBoxSizer(wxHORIZONTAL);
    const bool multiple = std::holds_alternative<std::vector<std::string>>(entry.value);
    auto *text = new wxTextCtrl(tab, wxID_ANY, "", wxDefaultPosition,
                                wxDefaultSize, multiple ? wxTE_MULTILINE : 0);
    if (multiple) text->SetMinSize(tab->FromDIP(wxSize(120, 70)));
    text->SetName(wxString::FromUTF8("theme-" + key.section + "-" + key.name));
    line->Add(text, 1, wxALIGN_CENTER_VERTICAL);
    add_wx_setting_controls(*line, *text, entry.definition);
    auto *clear = new wxButton(tab, wxID_ANY, wx_ui_text("Reset"));
    clear->SetName(wxString::FromUTF8("theme-default-" + key.section + "-" + key.name));
    clear->SetToolTip(wx_ui_text("Use global default"));
    line->Add(clear, 0, wxLEFT | wxALIGN_CENTER_VERTICAL, gap);
    form->Add(line, 1, wxEXPAND | wxRIGHT, gap);
    state->fields.push_back({key, text, false});
    const auto index = state->fields.size() - 1;
    text->Bind(wxEVT_TEXT, [state, index](wxCommandEvent &event) {
      if (!state->synchronizing) {
        state->fields[index].edited = true;
        preview_theme_colors(*state);
        state->changed();
      }
      event.Skip();
    });
    clear->Bind(wxEVT_BUTTON, [state, index](wxCommandEvent &) {
      if (state->selected == wxNOT_FOUND) return;
      auto &field = state->fields[index];
      auto &store = state->catalog.themes.at(state->selected).store;
      clear_explicit_setting_value(&store, field.key);
      field.text->ChangeValue(wxString::FromUTF8(wx_setting_text(
          setting_value_or_default(store, field.key, std::string()))));
      field.edited = false;
      sync_wx_setting_controls(*field.text);
      preview_theme_colors(*state);
      state->changed();
    });
  }
  state->category->SetSelection(0);
  state->category->Bind(wxEVT_CHOICE, [state](wxCommandEvent &event) {
    state->pages->SetSelection(event.GetSelection());
  });
  state->list->Bind(wxEVT_LISTBOX, [state](wxCommandEvent &event) {
    const auto next = event.GetSelection();
    if (!apply_theme_fields(state.get())) {
      state->list->SetSelection(state->selected);
      return;
    }
    show_theme(state.get(), next);
  });
  state->name->Bind(wxEVT_TEXT, [state](wxCommandEvent &) {
    if (state->synchronizing || state->selected == wxNOT_FOUND) return;
    auto &theme = state->catalog.themes.at(state->selected);
    theme.name = state->name->GetValue().utf8_string();
    state->changed();
    state->list->SetString(state->selected, state->name->GetValue());
    const auto errors = validate_settings_themes(state->catalog);
    state->status->SetLabel(errors.empty() ? wxString() :
                            wxString::FromUTF8(errors.front()));
  });
  add->Bind(wxEVT_BUTTON, [state](wxCommandEvent &) { add_theme(state.get(), false); });
  state->duplicate->Bind(wxEVT_BUTTON, [state](wxCommandEvent &) {
    add_theme(state.get(), true);
  });
  state->remove->Bind(wxEVT_BUTTON, [state](wxCommandEvent &) {
    if (state->selected == wxNOT_FOUND) return;
    if (!theme_references(*state, state->catalog.themes.at(state->selected).id).empty())
      return;
    state->catalog.themes.erase(state->catalog.themes.begin() + state->selected);
    state->list->Delete(state->selected);
    show_theme(state.get(), state->catalog.themes.empty() ? wxNOT_FOUND : 0);
    state->changed();
  });
  for (const auto &theme : state->catalog.themes)
    state->list->Append(wxString::FromUTF8(theme.name));
  show_theme(state.get(), state->catalog.themes.empty() ? wxNOT_FOUND : 0);
  return page;
}

WxLauncherGlobalDialog::WxLauncherGlobalDialog(
    wxWindow *parent, const std::filesystem::path &path,
    const std::string &current_draft_theme_id)
    : wxDialog(parent, wxID_ANY, wx_ui_text("Application settings"), wxDefaultPosition,
               wxSize(FromDIP(1000), FromDIP(640)), wxDEFAULT_DIALOG_STYLE | wxRESIZE_BORDER) {
  auto session = std::make_shared<SettingsEditSession>(begin_settings_edit(
      path, path.parent_path() / "theme.ini", 12.0));
  auto draft = std::make_shared<SettingsStore>(session->global);
  auto fields = std::make_shared<std::vector<GlobalField>>();
  auto themes = std::make_shared<ThemeEditorState>();
  themes->catalog = session->catalog;
  themes->global = draft.get();
  themes->connection_directory = path.parent_path() / "connections";
  themes->current_draft_theme_id = current_draft_theme_id;
  auto *main = new wxBoxSizer(wxVERTICAL);
  auto *pages = new wxNotebook(this, wxID_ANY);
  const auto gap = FromDIP(8);
  const auto add_page = [gap](wxBookCtrlBase *notebook, const wxString &title) {
    auto *page = new wxPanel(notebook);
    auto *form = new wxFlexGridSizer(2, gap, gap);
    form->AddGrowableCol(1);
    page->SetSizer(form);
    notebook->AddPage(page, title);
    return page;
  };
  auto *application = add_page(pages, wx_ui_text("Application"));
  auto *defaults_container = new wxPanel(pages);
  auto *defaults_layout = new wxBoxSizer(wxVERTICAL);
  auto *defaults_category = new wxChoice(defaults_container, wxID_ANY);
  defaults_layout->Add(defaults_category, 0, wxEXPAND | wxBOTTOM, gap);
  auto *defaults_scroll = new wxScrolledWindow(defaults_container);
  auto *defaults_scroll_layout = new wxBoxSizer(wxVERTICAL);
  auto *defaults = new wxSimplebook(defaults_scroll, wxID_ANY);
  defaults_scroll_layout->Add(defaults, 1, wxEXPAND);
  defaults_scroll->SetSizer(defaults_scroll_layout);
  enable_scrolling_when_sized(*defaults_scroll, gap);
  defaults_scroll->Hide();
  defaults_layout->Add(defaults_scroll, 1, wxEXPAND);
  defaults_container->SetSizer(defaults_layout);
  pages->AddPage(defaults_container, wx_ui_text("Connection defaults"));
  std::map<std::string, wxPanel *> sections;
  defaults_category->SetName("default-categories");
  for (const auto &[section, title] : editor_pages)
    sections.emplace(section, add_page(defaults, wx_ui_text(title)));
  for (std::size_t index = 0; index < defaults->GetPageCount(); ++index)
    defaults_category->Append(defaults->GetPageText(index));
  defaults_category->SetSelection(0);
  defaults_category->Bind(wxEVT_CHOICE, [defaults](wxCommandEvent &event) {
    defaults->SetSelection(event.GetSelection());
  });
  pages->AddPage(create_themes_page(pages, themes, gap), wx_ui_text("Themes"));
  auto *about = new wxPanel(pages);
  auto *about_layout = new wxBoxSizer(wxVERTICAL);
  auto *information = new wxStaticText(about, wxID_ANY, wx_launcher_information(parent));
  information->SetName("application-information");
  about_layout->Add(information, 0, wxALL, 2 * gap);
  about->SetSizer(about_layout);
  pages->AddPage(about, wx_ui_text("About"));
  pages->Bind(wxEVT_NOTEBOOK_PAGE_CHANGED,
      [pages, defaults_scroll, themes](wxBookCtrlEvent &event) {
        defaults_scroll->Hide();
        themes->scroll->Hide();
        themes->list->Hide();
        const auto selected = event.GetSelection();
        pages->CallAfter([pages, defaults_scroll, themes, selected] {
          if (pages->GetSelection() != selected) return;
          defaults_scroll->Show(selected == 1);
          themes->scroll->Show(selected == 2);
          themes->list->Show(selected == 2);
          pages->GetPage(selected)->Layout();
          themes->list->GetParent()->Layout();
          pages->Layout();
        });
        event.Skip();
      });
  auto *status = new wxStaticText(this, wxID_ANY, "", wxDefaultPosition, wxDefaultSize,
                                  wxST_ELLIPSIZE_END | wxST_NO_AUTORESIZE);
  auto *save = new wxButton(this, wxID_SAVE);
  auto *cancel = new wxButton(this, wxID_CANCEL);
  const auto validate = [this, session, fields, status, pages, save, cancel, theme = themes.get()](SettingsStore &candidate) {
    if (!session->loaded) { save->Disable(); return false; }
    wxString message;
    std::vector<SettingValidationIssue> issues;
    for (const auto &field : *fields) {
      if (field.edited && (!wx_setting_input_complete(*field.text) ||
          !set_wx_setting_text(&candidate, field.key, field.text->GetValue().utf8_string())))
        issues.push_back({{field.key}, "Invalid value"});
    }
    if (issues.empty()) issues = wx_setting_issues(candidate, {});
    for (const auto &field : *fields) {
      const auto problem = std::find_if(issues.begin(), issues.end(), [&](const auto &issue) {
        return std::any_of(issue.fields.begin(), issue.fields.end(), [&](const auto &key) {
          return key.section == field.key.section && key.name == field.key.name;
        });
      });
      const bool invalid = problem != issues.end();
      field.text->SetBackgroundColour(invalid ? wxColour(255, 213, 213) : wxNullColour);
      if (invalid && message.empty())
        message = wx_setting_label(field.key) + " — " + wx_ui_text(problem->message.c_str());
    }
    const auto theme_errors = validate_settings_themes(theme->catalog);
    if (!theme_errors.empty() && message.empty()) message = wx_ui_text(theme_errors.front().c_str());
    const bool valid = issues.empty() && theme_errors.empty();
    const bool dirty = theme->edited || settings_store_is_dirty(candidate) ||
        std::any_of(fields->begin(), fields->end(), [](const auto &field) { return field.edited; });
    const bool close_only = pages->GetSelection() == 3 && !dirty;
    save->Show(!close_only);
    cancel->SetLabelText(wx_ui_text(close_only ? "Close" : "Cancel"));
    status->SetLabelText(message);
    save->Enable(valid && dirty);
    Layout();
    return valid;
  };
  const auto refresh = [draft, validate] {
    auto candidate = *draft;
    validate(candidate);
  };
  themes->changed = [theme = themes.get(), refresh] {
    theme->edited = true;
    refresh();
  };
  pages->Bind(wxEVT_NOTEBOOK_PAGE_CHANGED, [refresh](wxBookCtrlEvent &event) {
    refresh();
    event.Skip();
  });
  fields->reserve(draft->entries.size());
  for (const auto *item : wx_editor_entries(*draft)) {
    const auto &entry = *item;
    const auto &key = entry.definition.key;
    auto *page = setting_is_inheritable(key) ? sections.at(wx_setting_page(key)) :
                                                application;
    auto *form = page->GetSizer();
    form->Add(new wxStaticText(page, wxID_ANY, wx_setting_label(key)),
              0, wxALIGN_CENTER_VERTICAL | wxLEFT, gap);
    auto *line = new wxBoxSizer(wxHORIZONTAL);
    const bool multiple = std::holds_alternative<std::vector<std::string>>(entry.value);
    auto *text = new wxTextCtrl(page, wxID_ANY, "", wxDefaultPosition, wxDefaultSize,
                                multiple ? wxTE_MULTILINE : 0);
    if (multiple) text->SetMinSize(page->FromDIP(wxSize(120, 70)));
    text->SetName(wxString::FromUTF8("global-" + key.section + "-" + key.name));
    text->ChangeValue(wxString::FromUTF8(entry.invalid_raw_value
        ? *entry.invalid_raw_value : wx_setting_text(entry.value)));
    auto *clear = new wxButton(page, wxID_ANY, wx_ui_text("Reset"));
    clear->SetName(wxString::FromUTF8("default-" + key.section + "-" + key.name));
    clear->SetToolTip(wx_ui_text("Use built-in default"));
    line->Add(text, 1, wxALIGN_CENTER_VERTICAL);
    if (key.section == "general" && key.name == "new_window") {
      // Keep the validated setting in the text control while presenting saved
      // connections as the only visible choices.
      text->Hide();
      auto *connections = new wxChoice(page, wxID_ANY);
      connections->SetName("new-window-connections");
      auto names = std::make_shared<std::vector<std::string>>();
      names->push_back("");
      connections->Append(wx_ui_text("None"));
      for (const auto &profile : list_connection_profiles(path.parent_path() / "connections")) {
        names->push_back(profile.name);
        connections->Append(wxString::FromUTF8(profile.name));
      }
      const auto initial = text->GetValue().utf8_string();
      const auto found = std::find(names->begin(), names->end(), initial);
      if (found == names->end()) {
        names->push_back(initial);
        connections->Append(wxString::FromUTF8(initial) + " (" +
                            wx_ui_text("Unavailable") + ")");
        connections->SetSelection(names->size() - 1);
      } else connections->SetSelection(std::distance(names->begin(), found));
      line->Add(connections, 1, wxEXPAND);
      connections->Bind(wxEVT_CHOICE, [text, names](wxCommandEvent &event) {
        text->SetValue(wxString::FromUTF8(names->at(event.GetSelection())));
      });
      text->Bind(wxEVT_TEXT, [text, connections, names](wxCommandEvent &event) {
        const auto value = text->GetValue().utf8_string();
        const auto found = std::find(names->begin(), names->end(), value);
        connections->SetSelection(found == names->end() ? wxNOT_FOUND :
            static_cast<int>(std::distance(names->begin(), found)));
        event.Skip();
      });
    }
    add_wx_setting_controls(*line, *text, entry.definition);
    line->Add(clear, 0, wxLEFT | wxALIGN_CENTER_VERTICAL, gap);
    form->Add(line, 1, wxEXPAND | wxRIGHT, gap);
    fields->push_back({key, text, false});
    const auto index = fields->size() - 1;
    text->Bind(wxEVT_TEXT, [fields, index, refresh](wxCommandEvent &event) {
      (*fields)[index].edited = true;
      refresh();
      event.Skip();
    });
    clear->Bind(wxEVT_BUTTON, [draft, fields, index, refresh](wxCommandEvent &) {
      auto &field = (*fields)[index];
      clear_explicit_setting_value(draft.get(), field.key);
      field.text->ChangeValue(wxString::FromUTF8(wx_setting_text(
          setting_value_or_default(*draft, field.key, std::string()))));
      field.edited = false;
      sync_wx_setting_controls(*field.text);
      refresh();
    });
  }
  main->Add(pages, 1, wxEXPAND | wxALL, gap);
  status->SetName("settings-save-status");
  if (!session->loaded) {
    status->SetLabel(session->warnings.empty() ? wx_ui_text("Could not load settings") :
                     wxString::FromUTF8(session->warnings.front()));
    pages->Disable();
  }
  main->Add(status, 0, wxEXPAND | wxLEFT | wxRIGHT, gap);
  auto *buttons = new wxStdDialogButtonSizer();
  buttons->AddButton(save);
  buttons->AddButton(cancel);
  buttons->Realize();
  main->Add(buttons, 0, wxALIGN_RIGHT | wxALL, gap);
  SetSizer(main);
  refresh();
  save->Bind(wxEVT_BUTTON, [this, session, draft, validate, themes, status](wxCommandEvent &) {
    auto candidate = *draft;
    if (!validate(candidate)) return;
    *draft = std::move(candidate);
    if (!apply_theme_fields(themes.get())) return;
    for (const auto &original : session->catalog.themes) {
      const auto retained = std::any_of(themes->catalog.themes.begin(), themes->catalog.themes.end(),
          [&original](const SettingsTheme &theme) { return theme.id == original.id; });
      if (!retained && !theme_references(*themes, original.id).empty()) {
        status->SetLabel(wx_ui_text("Theme is still used by connections:") + " " +
                         wxString::FromUTF8(original.name));
        return;
      }
    }
    const auto saved = save_settings_edit(session.get(), *draft, themes->catalog);
    if (!saved.complete) {
      status->SetLabel(saved.warnings.empty() ? wx_ui_text("Could not save settings") :
                       wxString::FromUTF8(saved.warnings.front()));
      return;
    }
    EndModal(wxID_SAVE);
  });
}

} // namespace elder_terms
