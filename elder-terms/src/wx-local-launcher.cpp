// elder-terms: A terminal application, inspired by personal computing in the 1990s.
// Copyright (c) Kouji Matsui. (@kekyo@mi.kekyo.net)
// Under MIT.
// https://github.com/kekyo/elder-terms/

#include "wx-local-launcher.h"
#include "connection-catalog.h"
#include "../../elder-terms-terminal/src/wx/terminal-host.h"
#include "../../shared/src/settings/settings-path.h"

#include <elder-terms/settings/local-session-settings.h>
#include <memory>
#include <glib.h>
#include <wx/button.h>
#include <wx/frame.h>
#include <wx/listbox.h>
#include <wx/menu.h>
#include <wx/msgdlg.h>
#include <wx/notebook.h>
#include <wx/panel.h>
#include <wx/sizer.h>
#include <wx/splitter.h>
#include <wx/stattext.h>
#include <wx/textctrl.h>

namespace elder_terms {

static std::string remote_kind(const std::filesystem::path &path) {
  std::unique_ptr<GKeyFile, decltype(&g_key_file_unref)> file(
      g_key_file_new(), &g_key_file_unref);
  if (!g_key_file_load_from_file(file.get(), glib_filename(path).c_str(),
                                 G_KEY_FILE_NONE, nullptr)) return {};
  std::unique_ptr<gchar, decltype(&g_free)> kind(
      g_key_file_get_string(file.get(), "general", "type", nullptr), g_free);
  if (!kind) return {};
  const std::string value = kind.get();
  return value == "ssh" || value == "telnet" || value == "serial" ? value : "";
}

class LocalLauncher final : public wxFrame {
  struct Field {
    SettingKey key;
    wxTextCtrl *text = nullptr;
    wxButton *reset = nullptr;
  };
  const std::filesystem::path directory;
  const std::function<bool(const LocalShellConnectionSettings &)> connect_local;
  const std::function<bool(const RemoteConnectionProfile &)> connect_remote;
  std::vector<ConnectionProfile> profiles;
  std::optional<std::filesystem::path> current;
  SettingsStore inherited;
  SettingsStore store;
  wxListBox *list;
  wxNotebook *pages;
  wxTextCtrl *name;
  wxButton *save;
  wxButton *open;
  Field command{local_command_line_setting_key()};
  Field type{local_terminal_type_setting_key()};
  bool dirty = false;
  bool selected_remote = false;

  bool confirm_discard() {
    return !dirty || wxMessageBox(_("Discard unsaved changes?"), _("Connections"),
        wxYES_NO | wxNO_DEFAULT | wxICON_QUESTION, this) == wxYES;
  }

  void title() {
    const auto label = current ? name->GetValue() : _("New connection");
    SetTitle((dirty ? "* " : "") + label + " - elder-terms");
  }

  void changed() {
    dirty = true;
    title();
    SetStatusText(_("Unsaved changes"));
  }

  void error(const wxString &message) {
    SetTitle(_("Invalid settings") + " - elder-terms");
    SetStatusText(message);
  }

  void show_field(Field &field) {
    field.text->ChangeValue(wxString::FromUTF8(
        setting_string_value_or_default(store, field.key, "")));
    field.reset->Enable(setting_has_explicit_value(store, field.key));
  }

  void add_field(wxPanel &page, Field &field, const wxString &label) {
    const auto gap = FromDIP(8);
    auto *sizer = page.GetSizer();
    sizer->Add(new wxStaticText(&page, wxID_ANY, label), 0, wxALL, gap);
    auto *line = new wxBoxSizer(wxHORIZONTAL);
    field.text = new wxTextCtrl(&page, wxID_ANY);
    field.reset = new wxButton(&page, wxID_ANY, _("Inherit"));
    line->Add(field.text, 1, wxALIGN_CENTER_VERTICAL);
    line->Add(field.reset, 0, wxLEFT | wxALIGN_CENTER_VERTICAL, gap);
    sizer->Add(line, 0, wxEXPAND | wxLEFT | wxRIGHT, gap);
    field.text->Bind(wxEVT_TEXT, [this, &field](wxCommandEvent &) {
      field.reset->Enable();
      changed();
    });
    field.reset->Bind(wxEVT_BUTTON, [this, &field](wxCommandEvent &) {
      clear_explicit_setting_value(&store, field.key);
      show_field(field);
      changed();
    });
  }

  void select(int index) {
    current.reset();
    dirty = false;
    selected_remote = false;
    list->SetSelection(index);
    name->SetEditable(index == wxNOT_FOUND);
    store = create_local_shell_profile(inherited);
    std::string reason;
    if (index == wxNOT_FOUND) {
      name->ChangeValue("");
    } else {
      const auto &profile = profiles.at(index);
      current = profile.path;
      name->ChangeValue(wxString::FromUTF8(profile.name));
      auto loaded = load_local_shell_settings(*current, inherited);
      if (loaded.status == LocalShellSettingsLoadStatus::loaded)
        store = std::move(loaded.store);
      else if (loaded.status == LocalShellSettingsLoadStatus::connection_kind_mismatch) {
        selected_remote = !remote_kind(*current).empty();
        if (!selected_remote) reason = _("Unsupported connection type").utf8_string();
      }
      else
        reason = loaded.error;
    }
    show_field(command);
    show_field(type);
    const bool valid = reason.empty();
    pages->Enable(valid && !selected_remote);
    save->Enable(valid && !selected_remote);
    open->Enable(valid);
    if (valid) {
      title();
      SetStatusText(selected_remote
          ? _("F5 opens the saved connection.")
          : _("F5 opens the connection. Inherit restores the default value."));
    } else {
      error(wxString::FromUTF8(reason));
    }
  }

  int selected_index() const {
    if (current) {
      for (std::size_t i = 0; i < profiles.size(); ++i)
        if (profiles[i].path == *current) return static_cast<int>(i);
    }
    return wxNOT_FOUND;
  }

  void reload() {
    const auto defaults = create_settings_store(local_shell_connection_setting_definitions());
    auto global = load_local_shell_settings(directory.parent_path() / "global.ini", defaults);
    if (global.status != LocalShellSettingsLoadStatus::loaded &&
        global.status != LocalShellSettingsLoadStatus::file_missing) {
      error(wxString::FromUTF8(global.error));
      pages->Disable();
      list->Disable();
      save->Disable();
      open->Disable();
      return;
    }
    inherited = std::move(global.store);
    profiles = list_connection_profiles(directory);
    list->Enable();
    list->Clear();
    for (const auto &profile : profiles) list->Append(wxString::FromUTF8(profile.name));
    const int index = selected_index();
    select(index == wxNOT_FOUND && !profiles.empty() ? 0 : index);
  }

  void focus_field(wxTextCtrl *input) {
    if (!pages->IsEnabled()) return;
    pages->SetSelection(input == name ? 0 : 1);
    input->SetFocus();
    input->SelectAll();
  }

  bool apply(bool persist) {
    if (selected_remote) {
      if (persist || !current || !open->IsEnabled()) return false;
      if (!connect_remote(RemoteConnectionProfile{*current, {}})) {
        error(_("Could not start the connection."));
        return false;
      }
      Hide();
      return true;
    }
    if (!pages->IsEnabled()) return false;
    auto candidate = store;
    for (auto *field : {&command, &type}) {
      if (!field->reset->IsEnabled()) continue;
      const auto text = field->text->GetValue().utf8_string();
      if (!set_explicit_setting_value(&candidate, field->key, text)) {
        std::string reason;
        if (field == &command) local_command_line_is_valid(text, &reason);
        error(reason.empty() ? _("Terminal type must not be blank.") : wxString::FromUTF8(reason));
        focus_field(field->text);
        return false;
      }
    }
    if (!persist) {
      if (!connect_local(local_shell_connection_settings(candidate))) {
        error(_("Could not start the local shell."));
        return false;
      }
      Hide();
      return true;
    }
    const auto saved = save_local_connection_profile(
        directory, current, name->GetValue().utf8_string(), candidate);
    if (!saved.saved) {
      error(saved.warnings.empty() ? _("Could not save the connection.") :
            wxString::FromUTF8(saved.warnings.front()));
      if (!current) focus_field(name);
      return false;
    }
    current = saved.path;
    reload();
    list->SetFocus();
    return true;
  }

public:
  LocalLauncher(const std::filesystem::path &root,
      std::function<bool(const LocalShellConnectionSettings &)> start_local,
      std::function<bool(const RemoteConnectionProfile &)> start_remote)
      : wxFrame(nullptr, wxID_ANY, "elder-terms"),
        directory(root.empty() ? default_connection_directory() : root / "connections"),
        connect_local(std::move(start_local)),
        connect_remote(std::move(start_remote)) {
    auto *main = new wxBoxSizer(wxVERTICAL);
    auto *split = new wxSplitterWindow(this, wxID_ANY, wxDefaultPosition, wxDefaultSize,
                                        wxSP_LIVE_UPDATE | wxSP_3D);
    list = new wxListBox(split, wxID_ANY);
    pages = new wxNotebook(split, wxID_ANY);
    auto *general = new wxPanel(pages);
    auto *local = new wxPanel(pages);
    auto *form = new wxBoxSizer(wxVERTICAL);
    const auto gap = FromDIP(8);
    form->Add(new wxStaticText(general, wxID_ANY, _("Connection name")), 0, wxALL, gap);
    name = new wxTextCtrl(general, wxID_ANY);
    form->Add(name, 0, wxEXPAND | wxLEFT | wxRIGHT, gap);
    general->SetSizer(form);
    local->SetSizer(new wxBoxSizer(wxVERTICAL));
    add_field(*local, command, _("Command line (blank for the default shell)"));
    add_field(*local, type, _("Terminal type (TERM)"));
    pages->AddPage(general, _("General"));
    pages->AddPage(local, _("Local"));
    split->SetMinimumPaneSize(FromDIP(100));
    split->SplitVertically(list, pages, FromDIP(175));
    main->Add(split, 1, wxEXPAND | wxALL, gap);
    auto *buttons = new wxBoxSizer(wxHORIZONTAL);
    auto *create = new wxButton(this, wxID_NEW);
    buttons->Add(create);
    buttons->AddStretchSpacer();
    save = new wxButton(this, wxID_SAVE);
    open = new wxButton(this, wxID_OPEN, _("Connect"));
    buttons->Add(save);
    buttons->Add(open, 0, wxLEFT, gap);
    main->Add(buttons, 0, wxEXPAND | wxLEFT | wxRIGHT | wxBOTTOM, gap);
    SetSizer(main);
    CreateStatusBar();
    auto *menu = new wxMenu();
    menu->Append(wxID_NEW, _("New\tCtrl+N"));
    menu->Append(wxID_SAVE, _("Save\tCtrl+S"));
    menu->Append(wxID_REFRESH, _("Reload\tCtrl+R"));
    menu->Append(wxID_OPEN, _("Connect\tF5"));
    menu->AppendSeparator();
    for (const auto &[label, input] : {
        std::pair{_("Connection name\tCtrl+1"), name},
        std::pair{_("Command line\tCtrl+2"), command.text},
        std::pair{_("Terminal type\tCtrl+3"), type.text}}) {
      const auto id = menu->Append(wxID_ANY, label)->GetId();
      Bind(wxEVT_MENU, [this, input](wxCommandEvent &) { focus_field(input); }, id);
    }
    menu->AppendSeparator();
    menu->Append(wxID_EXIT, _("Quit\tCtrl+Q"));
    auto *bar = new wxMenuBar();
    bar->Append(menu, _("Connections"));
    SetMenuBar(bar);
    SetMinClientSize(FromDIP(wxSize(500, 260)));
    SetClientSize(FromDIP(wxSize(760, 440)));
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
        case wxID_EXIT: Close(); break;
        default: event.Skip(); break;
      }
    };
    Bind(wxEVT_MENU, action);
    Bind(wxEVT_BUTTON, action);
    Bind(wxEVT_CLOSE_WINDOW, [this](wxCloseEvent &event) {
      if (event.CanVeto() && !confirm_discard()) event.Veto();
      else event.Skip();
    });
    list->Bind(wxEVT_LISTBOX, [this](wxCommandEvent &event) {
      if (confirm_discard()) select(event.GetSelection());
      else list->SetSelection(selected_index());
    });
    list->Bind(wxEVT_LISTBOX_DCLICK, [this](wxCommandEvent &) { apply(false); });
    name->Bind(wxEVT_TEXT, [this](wxCommandEvent &) { changed(); });
    reload();
    if (profiles.empty()) focus_field(name);
    else list->SetFocus();
  }
};

wxFrame *create_local_launcher(const std::filesystem::path &root,
    std::function<bool(const LocalShellConnectionSettings &)> connect_local,
    std::function<bool(const RemoteConnectionProfile &)> connect_remote) {
  return new LocalLauncher(root, std::move(connect_local), std::move(connect_remote));
}

}
