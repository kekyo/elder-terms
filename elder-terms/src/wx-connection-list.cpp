// elder-terms: A terminal application, inspired by personal computing in the 1990s.
// Copyright (c) Kouji Matsui. (@kekyo@mi.kekyo.net)
// Under MIT.
// https://github.com/kekyo/elder-terms/

#include "wx-connection-list.h"
#include "connection-repository.h"
#include "../../shared/src/settings/settings-path.h"

#include <algorithm>
#include <system_error>

#include <glib.h>
#include <wx/filefn.h>
#include <wx/filename.h>
#include <wx/frame.h>
#include <wx/fswatcher.h>
#include <wx/evtloop.h>
#include <wx/dc.h>
#include <wx/settings.h>
#include <wx/statbmp.h>
#include <wx/weakref.h>
#include "wx-connection-icon.h"
#include "../../elder-terms-terminal/src/wx/terminal-dispatcher.h"
#include <elder-terms/connection-icon.h>
#include <wx/menu.h>
#include <wx/msgdlg.h>
#include <wx/textdlg.h>
#include <wx/utils.h>

namespace elder_terms {

struct WxConnectionRows::Row {
  wxString name;
  wxBitmap bitmap;
  cardio::cancellation_source cancellation;
  ~Row() { (void)cancellation.cancel(); }
};

WxConnectionRows::WxConnectionRows(wxWindow *parent)
    : wxVListBox(parent, wxID_ANY), dispatcher(terminal_dispatcher()) {}

void WxConnectionRows::OnDrawItem(wxDC &dc, const wxRect &rect, size_t index) const {
  const auto &row = *rows.at(index);
  const int edge = FromDIP(24);
  if (row.bitmap.IsOk())
    dc.DrawBitmap(row.bitmap, rect.x + FromDIP(4), rect.y + (rect.height - edge) / 2, true);
  dc.SetTextForeground(IsSelected(index) ? wxSystemSettings::GetColour(wxSYS_COLOUR_HIGHLIGHTTEXT)
                                         : GetForegroundColour());
  dc.DrawText(row.name, rect.x + edge + FromDIP(10), rect.y + (rect.height - dc.GetCharHeight()) / 2);
}

wxCoord WxConnectionRows::OnMeasureItem(size_t) const {
  return std::max(FromDIP(32), GetCharHeight() + FromDIP(6));
}

wxString WxConnectionRows::GetStringSelection() const {
  return GetSelection() == wxNOT_FOUND ? wxString() : rows.at(GetSelection())->name;
}

int WxConnectionRows::FindString(const wxString &label, bool case_sensitive) const {
  for (size_t i = 0; i < rows.size(); ++i)
    if (label.IsSameAs(rows[i]->name, case_sensitive)) return static_cast<int>(i);
  return wxNOT_FOUND;
}

int WxConnectionRows::HitTest(const wxPoint &point) const {
  const int index = VirtualHitTest(point.y);
  return index >= 0 && static_cast<size_t>(index) < rows.size() ? index : wxNOT_FOUND;
}

void WxConnectionRows::Clear() {
  wxVListBox::Clear();
  rows.clear();
}

void WxConnectionRows::Append(const wxString &name) {
  auto row = std::make_shared<Row>();
  row->name = name;
  rows.push_back(std::move(row));
  SetItemCount(rows.size());
}

void WxConnectionRows::Delete(size_t index) {
  rows.erase(rows.begin() + index);
  SetItemCount(rows.size());
}

void WxConnectionRows::SetString(size_t index, const wxString &name) {
  rows.at(index)->name = name;
  RefreshRow(index);
}

cardio::promise<void> load_wx_connection_image(std::string specification,
    cardio::cancellation cancellation,
    std::function<void(const wxBitmap &, const wxString &)> publish) {
  try {
    auto result = co_await load_connection_icon_async(std::move(specification), cancellation);
    if (!cancellation.is_cancellation_requested() && result.image)
      publish(wxBitmap(GDK_PIXBUF(g_object_ref(result.image.get()))), wxString::FromUTF8(result.error));
  } catch (const cardio::canceled_exception &) {
    // This row was removed or the user picked another icon.
  } catch (const std::exception &error) {
    if (!cancellation.is_cancellation_requested()) publish({}, wxString::FromUTF8(error.what()));
  }
}

void WxConnectionRows::set_icon(size_t index, const std::string &specification, wxStaticBitmap *preview) {
  if (index >= rows.size()) return;
  auto &row = rows[index];
  (void)row->cancellation.cancel();
  row->cancellation = cardio::cancellation_source{};
  auto show = [this, index, weak = std::weak_ptr<Row>(row),
               target = wxWeakRef<wxStaticBitmap>(preview), specification](
                  const wxBitmap &bitmap, const wxString &error) {
    auto current = weak.lock();
    if (!current) return;
    const auto scaled = [&](int size) {
      const int edge = FromDIP(size);
      return bitmap.IsOk() ? wxBitmap(bitmap.ConvertToImage().Scale(edge, edge, wxIMAGE_QUALITY_HIGH))
                           : wx_connection_thumbnail("default", edge);
    };
    current->bitmap = scaled(24);
    RefreshRow(index);
    if (target && static_cast<int>(index) == GetSelection()) {
      target->SetBitmap(scaled(28));
      target->SetToolTip(error.empty() ? wxString::FromUTF8(specification) : error);
    }
  };
  if (specification.starts_with("file:")) {
    show({}, {});
    cardio::fire_and_forget(load_wx_connection_image(specification, row->cancellation.get_cancellation(),
                                          std::move(show)));
  } else {
    show(wx_connection_thumbnail(specification, FromDIP(40)), {});
  }
}

std::string next_connection_copy_name(
    const std::string &source_name,
    const std::vector<ConnectionProfile> &profiles) {
  for (unsigned int suffix = 2;; ++suffix) {
    const std::string candidate =
        source_name + " (" + std::to_string(suffix) + ")";
    if (validate_connection_name(candidate, profiles, std::nullopt).valid)
      return candidate;
  }
}

static wxString wx_path(const std::filesystem::path &path) {
#ifdef _WIN32
  return wxString(path.wstring());
#else
  return wxString::FromUTF8(path.string());
#endif
}

static std::filesystem::path native_path(const wxString &path) {
#ifdef _WIN32
  return std::filesystem::path(path.ToStdWstring());
#else
  return std::filesystem::path(path.utf8_string());
#endif
}

static std::optional<std::string> read_profile_content(
    const std::filesystem::path &path) {
  gchar *contents = nullptr;
  gsize length = 0;
  if (!g_file_get_contents(glib_filename(path).c_str(), &contents, &length, nullptr))
    return std::nullopt;
  const std::string result(contents, length);
  g_free(contents);
  return result;
}

static std::string connection_id(const std::optional<std::string> &contents) {
  if (!contents) return {};
  auto file = std::unique_ptr<GKeyFile, decltype(&g_key_file_unref)>(
      g_key_file_new(), g_key_file_unref);
  if (!g_key_file_load_from_data(file.get(), contents->data(), contents->size(),
                                 G_KEY_FILE_NONE, nullptr)) return {};
  auto id = std::unique_ptr<gchar, decltype(&g_free)>(
      g_key_file_get_string(file.get(), "general", "connection_id", nullptr),
      g_free);
  return id && g_uuid_string_is_valid(id.get()) ? std::string(id.get()) :
                                                  std::string();
}

struct WxConnectionList::State {
  wxFrame &owner;
  WxConnectionRows &list;
  std::filesystem::path directory;
  WxConnectionListCallbacks callbacks;
  std::unique_ptr<wxFileSystemWatcher> watcher;
  std::optional<std::filesystem::path> observed_path;
  std::optional<std::string> observed_content;
  bool conflict = false;
  bool refresh_queued = false;
  bool conflict_prompted = false;
  std::optional<std::string> conflict_content;
  std::optional<std::filesystem::path> renamed_path;
  std::weak_ptr<State> self;

  State(wxFrame &owner_value, WxConnectionRows &list_value,
        const std::filesystem::path &directory_value,
        WxConnectionListCallbacks callbacks_value)
      : owner(owner_value), list(list_value), directory(directory_value),
        callbacks(std::move(callbacks_value)) {}

  void error(const wxString &title, const std::vector<std::string> &warnings) {
    const auto detail = warnings.empty() ? wxString() :
        wxString::FromUTF8(warnings.front());
    callbacks.show_error(detail.empty() ? title : title + ": " + detail);
  }

  void observe_selection() {
    observed_path = callbacks.current_path();
    observed_content = observed_path ? read_profile_content(*observed_path) :
                                       std::nullopt;
    conflict = false;
    conflict_prompted = false;
    conflict_content.reset();
  }

  bool before_save() {
    const auto path = callbacks.current_path();
    if (path != observed_path) observe_selection();
    if (path && read_profile_content(*path) != observed_content)
      conflict = true;
    if (!conflict) return true;
    wxMessageDialog dialog(&owner,
        _("The file changed or was removed outside elder-terms. Save your current edits in its place?"),
        _("Overwrite externally changed connection?"),
        wxYES_NO | wxNO_DEFAULT | wxICON_WARNING);
    dialog.SetYesNoLabels(_("Overwrite"), _("Cancel"));
    return dialog.ShowModal() == wxID_YES;
  }

  void select(const std::optional<std::filesystem::path> &path) {
    callbacks.select_profile(path);
    observe_selection();
  }

  void new_profile() {
    if (!callbacks.confirm_discard()) return;
    select(std::nullopt);
    callbacks.focus_name();
  }

  void rename(const ConnectionProfile &profile) {
    wxTextEntryDialog dialog(&owner, _("Connection name"),
                             _("Rename connection"),
                             wxString::FromUTF8(profile.name));
    if (dialog.ShowModal() != wxID_OK) return;
    const auto name = std::string(dialog.GetValue().utf8_string());
    const auto validation = validate_connection_name(
        name, callbacks.profiles(), profile.path);
    if (!validation.valid) {
      callbacks.show_error(wxString::FromUTF8(validation.error));
      return;
    }
    const auto result = rename_connection_profile(
        directory, profile.path, validation.name);
    if (!result.renamed) {
      error(_("Failed to rename connection"), result.warnings);
      return;
    }
    callbacks.replace_default_reference(profile.name, validation.name);
    callbacks.track_external_rename(result.path);
    observed_path = result.path;
    observed_content = read_profile_content(result.path);
    callbacks.refresh_list_preserving_editor();
  }

  void duplicate(const ConnectionProfile &profile) {
    const auto name = next_connection_copy_name(profile.name, callbacks.profiles());
    const auto result = callbacks.duplicate_profile(name);
    if (!result.saved) {
      error(_("Failed to duplicate connection"), result.warnings);
      return;
    }
    select(result.path);
  }

  void remove(const ConnectionProfile &profile) {
    wxMessageDialog dialog(&owner,
        wxString::Format(_("The connection \"%s\" will be permanently deleted."),
                         wxString::FromUTF8(profile.name)),
        _("Delete connection?"), wxYES_NO | wxNO_DEFAULT | wxICON_WARNING);
    dialog.SetYesNoLabels(_("Delete"), _("Cancel"));
    if (dialog.ShowModal() != wxID_YES) return;
    if (callbacks.is_dirty() && !callbacks.confirm_discard()) return;
    const auto result = delete_connection_profile(profile.path);
    if (!result.deleted) {
      error(_("Failed to delete connection"), result.warnings);
      return;
    }
    callbacks.replace_default_reference(profile.name, "");
    select_remaining();
  }

  void select_remaining() {
    const auto remaining = list_connection_profiles(directory);
    select(remaining.empty() ? std::nullopt :
           std::optional<std::filesystem::path>(remaining.front().path));
  }

  void edit_text(const std::optional<ConnectionProfile> &profile) {
    auto path = profile ? std::optional(profile->path) : callbacks.current_path();
    if (!path) {
      if (!callbacks.save_profile()) return;
      path = callbacks.current_path();
      observe_selection();
    }
    if (!path || !std::filesystem::is_regular_file(*path)) {
      callbacks.show_error(_("The connection file is no longer available."));
      return;
    }
    if (!wxLaunchDefaultApplication(wx_path(*path)))
      callbacks.show_error(_("Failed to open text editor"));
  }

  void context_menu(wxContextMenuEvent &event) {
    int index = list.GetSelection();
    if (event.GetPosition() != wxDefaultPosition)
      index = list.HitTest(list.ScreenToClient(event.GetPosition()));
    const auto profiles = callbacks.profiles();
    std::optional<ConnectionProfile> profile;
    if (index >= 0 && static_cast<std::size_t>(index) < profiles.size())
      profile = profiles[index];
    if (profile && callbacks.current_path() != profile->path) {
      if (!callbacks.confirm_discard()) return;
      select(profile->path);
    }

    wxMenu menu;
    const auto new_id = menu.Append(wxID_ANY, _("New connection"))->GetId();
    menu.Bind(wxEVT_MENU, [this](wxCommandEvent &) { new_profile(); }, new_id);
    if (profile) {
      menu.AppendSeparator();
      const auto rename_id = menu.Append(wxID_ANY, _("Rename\tF2"))->GetId();
      const auto copy_id = menu.Append(wxID_ANY, _("Duplicate"))->GetId();
      const auto remove_id = menu.Append(wxID_ANY, _("Delete"))->GetId();
      const auto edit_id = menu.Append(wxID_ANY, _("Edit in text editor"))->GetId();
      menu.Bind(wxEVT_MENU, [this, profile](wxCommandEvent &) { rename(*profile); }, rename_id);
      menu.Bind(wxEVT_MENU, [this, profile](wxCommandEvent &) { duplicate(*profile); }, copy_id);
      menu.Bind(wxEVT_MENU, [this, profile](wxCommandEvent &) { remove(*profile); }, remove_id);
      menu.Bind(wxEVT_MENU, [this, profile](wxCommandEvent &) { edit_text(profile); }, edit_id);
    } else if (!callbacks.current_path()) {
      const auto save_id = menu.Append(wxID_SAVE, _("Save"))->GetId();
      const auto edit_id = menu.Append(wxID_ANY, _("Save and open in text editor"))->GetId();
      const auto rename_id = menu.Append(wxID_ANY, _("Rename\tF2"))->GetId();
      const auto cancel_id = menu.Append(wxID_CANCEL, _("Cancel new connection"))->GetId();
      menu.Bind(wxEVT_MENU, [this](wxCommandEvent &) { callbacks.save_profile(); }, save_id);
      menu.Bind(wxEVT_MENU, [this](wxCommandEvent &) { callbacks.focus_name(); }, rename_id);
      menu.Bind(wxEVT_MENU, [this, profiles](wxCommandEvent &) {
        if (!callbacks.confirm_discard()) return;
        if (!profiles.empty()) select(profiles.front().path);
        else select(std::nullopt);
      }, cancel_id);
      menu.Bind(wxEVT_MENU, [this](wxCommandEvent &) { edit_text(std::nullopt); }, edit_id);
    }
    list.PopupMenu(&menu);
  }

  void changed(wxFileSystemWatcherEvent &event) {
    if (event.IsError()) {
      callbacks.show_error(_("Failed to monitor connections") + ": " +
                           event.GetErrorDescription());
      return;
    }
    if ((event.GetChangeType() & wxFSW_EVENT_RENAME) != 0 && observed_path &&
        native_path(event.GetPath().GetFullPath()) == *observed_path) {
      const auto next = native_path(event.GetNewPath().GetFullPath());
      const auto old_id = connection_id(observed_content);
      const auto new_id = connection_id(read_profile_content(next));
      if (!old_id.empty() && old_id == new_id) renamed_path = next;
    }
    if (refresh_queued) return;
    refresh_queued = true;
    list.CallAfter([weak = self] {
      if (const auto state = weak.lock()) state->refresh();
    });
  }

  void refresh() {
    refresh_queued = false;
    if (renamed_path) {
      const auto next = *renamed_path;
      renamed_path.reset();
      callbacks.track_external_rename(next);
      observed_path = next;
    }
    const auto path = callbacks.current_path();
    if (path != observed_path) observe_selection();
    if (path) {
      const auto content = read_profile_content(*path);
      if (content != observed_content) {
        if (connection_profile_only_gained_id(observed_content, content)) {
          observed_content = content;
        } else if (callbacks.is_dirty()) {
          conflict = true;
          if (!conflict_prompted || content != conflict_content) {
            conflict_prompted = true;
            conflict_content = content;
            wxMessageDialog dialog(&owner,
                _("Reload the file and discard your unsaved changes, or keep editing. Saving kept edits will require confirmation before overwriting the file."),
                _("Connection changed outside elder-terms"),
                wxYES_NO | wxNO_DEFAULT | wxICON_WARNING);
            dialog.SetYesNoLabels(_("Reload from file"), _("Keep edits"));
            if (dialog.ShowModal() == wxID_YES) {
              if (content) select(path);
              else select_remaining();
              return;
            }
          }
        } else if (content) {
          select(path);
          return;
        } else {
          select_remaining();
          return;
        }
      }
    }
    callbacks.refresh_list_preserving_editor();
  }

  void start_watcher() {
    if (watcher || wxEventLoopBase::GetActive() == nullptr) return;
    std::error_code error;
    std::filesystem::create_directories(directory, error);
    if (error) {
      callbacks.show_error(_("Failed to monitor connections") + ": " +
                           wxString::FromUTF8(error.message()));
      return;
    }
    watcher = std::make_unique<wxFileSystemWatcher>();
    watcher->SetOwner(&list);
    // Reading the selected INI to check for conflicts also produces ACCESS
    // events. Listening to them would continuously rebuild the list.
    const int changes = wxFSW_EVENT_CREATE | wxFSW_EVENT_DELETE |
                        wxFSW_EVENT_MODIFY | wxFSW_EVENT_RENAME;
    if (!watcher->Add(wxFileName::DirName(wx_path(directory)), changes)) {
      callbacks.show_error(_("Failed to monitor connections"));
      watcher.reset();
    }
  }
};

WxConnectionList::WxConnectionList(wxFrame &owner, WxConnectionRows &list,
                                   const std::filesystem::path &directory,
                                   WxConnectionListCallbacks callbacks)
    : state(std::make_shared<State>(owner, list, directory,
                                    std::move(callbacks))) {
  const std::weak_ptr<State> weak = state;
  state->self = weak;
  list.Bind(wxEVT_CONTEXT_MENU, [weak](wxContextMenuEvent &event) {
    if (const auto state = weak.lock()) state->context_menu(event);
  });
  list.Bind(wxEVT_CHAR_HOOK, [weak](wxKeyEvent &event) {
    const auto state = weak.lock();
    if (!state) { event.Skip(); return; }
    if (event.GetKeyCode() != WXK_F2) {
      event.Skip();
      return;
    }
    const auto current = state->callbacks.current_path();
    const auto profiles = state->callbacks.profiles();
    const auto found = std::find_if(profiles.begin(), profiles.end(),
        [&current](const ConnectionProfile &profile) {
          return current && profile.path == *current;
        });
    if (found != profiles.end()) state->rename(*found);
    else state->callbacks.focus_name();
  });
  list.Bind(wxEVT_FSWATCHER, [weak](wxFileSystemWatcherEvent &event) {
    if (const auto state = weak.lock()) state->changed(event);
  });
  owner.Bind(wxEVT_IDLE, [weak](wxIdleEvent &event) {
    if (const auto state = weak.lock()) state->start_watcher();
    event.Skip();
  });
}

WxConnectionList::~WxConnectionList() {
  state->watcher.reset();
}

void WxConnectionList::observe_selection() { state->observe_selection(); }

bool WxConnectionList::before_save() { return state->before_save(); }

} // namespace elder_terms
