// elder-terms: A terminal application, inspired by personal computing in the 1990s.
// Copyright (c) Kouji Matsui. (@kekyo@mi.kekyo.net)
// Under MIT.
// https://github.com/kekyo/elder-terms/

#include "../../../shared/src/wx-menu-label.h"
#include "wx-transfer-window.h"
#ifdef __WXGTK__
#include "wx-file-profile.h"
#include "../../../elder-terms/src/wx-local-launcher.h"
#include "../../../elder-terms-terminal/src/wx/terminal-caption.h"
#include "../../../elder-terms-terminal/src/wx/terminal-host.h"
#include "../../../shared/src/connection-runtime/widget-background.h"
#include <elder-terms/settings.h>
#include <elder-terms/application-version.h>
#include <wx/weakref.h>
#include <wx/statusbr.h>
#include <wx/settings.h>
#include <wx/splitter.h>
#endif
#ifdef __WXGTK__
#include "wx-transfer-queue.h"
#include "file-hash.h"
#include <wx/textdlg.h>
#include <wx/msgdlg.h>
#include <wx/utils.h>
#include <ctime>
#include <set>
#include <wx/listctrl.h>
#include <wx/dnd.h>
#include <wx/dataobj.h>
#include <wx/evtloop.h>
#include <glib.h>
#else
#include "wx-transfer-job.h"
#endif
#include "wx-local-list.h"
#include "wx-transfer-context.h"

#include <algorithm>
#include <filesystem>
#include <utility>
#include <wx/app.h>
#include <wx/button.h>
#include <wx/frame.h>
#include <wx/gauge.h>
#include <wx/listbox.h>
#include <wx/menu.h>
#include <wx/msgdlg.h>
#include <wx/panel.h>
#include <wx/sizer.h>
#include <wx/stattext.h>
#include <wx/textctrl.h>

namespace elder_terms {

static std::filesystem::path local_path(const std::string &value) {
  return std::filesystem::path(std::u8string(value.begin(), value.end()));
}

static std::string path_text(const std::filesystem::path &path) {
  const auto utf8 = path.u8string();
  return std::string(utf8.begin(), utf8.end());
}

#ifndef __WXGTK__
static std::filesystem::path download_filename(const std::optional<std::string> &name) {
  if (!name || name->empty() || *name == "." || *name == ".." ||
      name->find_first_of("/\\:") != std::string::npos ||
      name->find('\0') != std::string::npos)
    throw std::runtime_error("Invalid local filename");
  const auto file = local_path(*name);
  if (file.has_root_path() || file.has_parent_path())
    throw std::runtime_error("Invalid local filename");
  return file;
}

#else
// The remote pane accepts real filenames, including drops from other applications.
class UploadTarget final : public wxFileDropTarget {
  std::function<bool(wxPoint, const wxArrayString &)> accept;
public:
  explicit UploadTarget(std::function<bool(wxPoint, const wxArrayString &)> callback)
      : accept(std::move(callback)) {}
  bool OnDropFiles(wxCoord x, wxCoord y, const wxArrayString &paths) override {
    return accept({x, y}, paths);
  }
};

static wxDataFormat pane_format() {
  return wxDataFormat("application/x-elder-terms-remote-files");
}

// Only the originating window knows the service identities. Never accept
// arbitrary paths from another process as remote operation identifiers.
class DownloadTarget final : public wxDropTarget {
  std::function<bool(wxPoint)> accept;
public:
  explicit DownloadTarget(std::function<bool(wxPoint)> callback)
      : wxDropTarget(new wxCustomDataObject(pane_format())), accept(std::move(callback)) {}
  wxDragResult OnData(wxCoord x, wxCoord y, wxDragResult) override {
    return GetData() && accept({x, y}) ? wxDragCopy : wxDragNone;
  }
};

// A file manager requests URIs synchronously. Defer the download until the
// filename format is requested so an internal drag never needs a second copy.
class ExportedFiles final : public wxDataObjectSimple {
  std::function<void(wxFileDataObject &)> prepare;
  mutable wxFileDataObject files;
  mutable bool requested = false;
public:
  explicit ExportedFiles(std::function<void(wxFileDataObject &)> callback)
      : wxDataObjectSimple(wxDF_FILENAME), prepare(std::move(callback)) {}
  size_t GetDataSize() const override {
    if (!requested) {
      requested = true;
      prepare(files);
    }
    return files.GetDataSize();
  }
  bool GetDataHere(void *buffer) const override {
    return GetDataSize() != 0 && files.GetDataHere(buffer);
  }
};

static cardio::promise<void> remove_failed_export(std::vector<std::string> paths) {
  try {
    co_await delete_file_transfer_items_async({}, FileTransferEndpoint::local, std::move(paths), {});
  } catch (const std::exception &error) {
    std::fprintf(stderr, "Cannot retire drag export: %s\n", error.what());
  }
}

static void append_item(wxListCtrl &list, const wxString &name, std::optional<std::uint64_t> size,
                        std::optional<std::int64_t> modified) {
  const auto row = list.InsertItem(list.GetItemCount(), name);
  if (size) list.SetItem(row, 1, wxString::FromUTF8(std::to_string(*size)));
  if (modified) {
    const std::time_t time = *modified;
    std::tm local{};
    char label[24];
    if (localtime_r(&time, &local) && std::strftime(label, sizeof(label), "%Y-%m-%d %H:%M", &local))
      list.SetItem(row, 2, wxString::FromUTF8(label));
  }
}
#endif

class WxTransferWindow final : public wxFrame {
  enum class Action { refresh, refresh_local, refresh_remote, upload, download };
  enum class Mode { normal, selected_folder, html, file };
  struct Pane {
    wxTextCtrl *address = nullptr;
#ifdef __WXGTK__
    wxListCtrl *list = nullptr;

    std::vector<size_t> selected() const {
      std::vector<size_t> rows;
      long item = -1;
      while ((item = list->GetNextItem(item, wxLIST_NEXT_ALL, wxLIST_STATE_SELECTED)) != -1)
        rows.push_back(static_cast<size_t>(item));
      return rows;
    }
#else
    wxListBox *list = nullptr;
#endif
    wxButton *up = nullptr;
    wxButton *refresh = nullptr;
  };
  wxString service;
#ifdef __WXGTK__
  TerminalCaption caption;
  WxTransferQueue queue{*this};
  wxString summary;
  bool uploading = false;
  wxWeakRef<wxFrame> editor;
  wxPanel *surface = nullptr;
#endif
  TransferWindowOptions options;
  OpenFileService open;
  std::shared_ptr<RemoteFileClient> client;
  Pane local;
  Pane remote;
  std::filesystem::path local_directory;
  std::vector<WxLocalItem> files;
  RemoteDirectorySnapshot snapshot;
  wxGauge *progress;
  wxButton *upload;
  wxButton *download;
  wxButton *refresh;
  wxButton *cancel;
  std::optional<cardio::promise<void>> operation;
  std::optional<cardio::promise<void>> closing;
  cardio::cancellation_source cancellation;
  bool busy = false;
  bool accepting_jobs = false;
  bool stopping = false;

#ifdef __WXGTK__
  void apply_appearance() {
    if (!options.profile) return;
    const auto &store = *options.profile->store;
    const TerminalFrameSettings style{
        .icon = general_connection_icon(store),
        .colors = general_color_settings(store),
        .border = general_show_border(store) ? general_border_width(store) : 0,
        .compact = general_compact_mode(store),
        .effects = terminal_titlebar_effects_settings(store)};
    caption.apply(style);
    caption.compact(style.compact);
    const auto color = [](const std::optional<RgbColor> &value) {
      return value ? wxColour(value->red, value->green, value->blue) : wxNullColour;
    };
    const auto &exterior = style.colors.exterior_background;
    SetBackgroundColour(color(exterior));
    GetStatusBar()->SetBackgroundColour(color(exterior));
    GetStatusBar()->SetForegroundColour(exterior ? color(contrasting_foreground(*exterior)) : wxNullColour);
    // A transparent panel would inherit the exterior behind its labels.
    const auto &background = style.colors.background;
    surface->SetBackgroundColour(background ? color(background) : wxSystemSettings::GetColour(wxSYS_COLOUR_BTNFACE));
    for (auto *child : surface->GetChildren())
      if (dynamic_cast<wxStaticText *>(child))
        child->SetForegroundColour(background ? color(contrasting_foreground(*background)) : wxNullColour);
    GetSizer()->GetItem(surface)->SetBorder(FromDIP(style.border));
    Layout();
    Refresh();
  }

  void edit_settings() {
    if (stopping || !options.profile) return;
    if (editor && !editor->IsBeingDeleted()) {
      editor->Raise();
      return;
    }
    editor = show_runtime_editor({*this, *options.profile->store, options.profile->path,
        [this](const SettingsStore &store, bool save) -> std::string {
      if (stopping || busy) return _("Wait for the file operation to finish.").utf8_string();
      try {
        const auto &profile = *options.profile;
        auto next = prepare_wx_file_service({profile.path, std::make_shared<SettingsStore>(store), profile.known_hosts});
        if (save) {
          const auto result = save_settings(store, profile.path);
          if (!result.saved)
            return result.warnings.empty() ? "Failed to save connection" : result.warnings.front();
        }
        // The old client must stop with its own proxy and shutdown callback.
        next.options.closed = options.closed;
        cancellation = cardio::cancellation_source();
        set_busy(true);
        operation.emplace(reopen(std::move(next)));
        return {};
      } catch (const std::exception &error) {
        return error.what();
      }
    }});
  }

  cardio::promise<void> reopen(WxFileService next) {
    co_await release_client();
    if (stopping) co_return;
    service = wxString::FromUTF8(next.name);
    options = std::move(next.options);
    open = std::move(next.open);
    local.address->ChangeValue(wxString::FromUTF8(options.local_directory));
    remote.address->ChangeValue(wxString::FromUTF8(options.remote_directory));
    local.list->DeleteAllItems();
    remote.list->DeleteAllItems();
    files.clear();
    snapshot = {};
    apply_appearance();
    SetTitle(_("Working") + " - " + service);
    co_await execute(Action::refresh, {});
  }
#endif

  void set_busy(bool value) {
    busy = value;
    for (auto *pane : {&local, &remote}) {
      pane->list->Enable(!value || accepting_jobs);
      pane->up->Enable(!value && client);
      pane->address->Enable(!value);
    }
    upload->Enable((!value || accepting_jobs) && client && client->path_capabilities(snapshot.canonical_path).create_children);
    download->Enable((!value || accepting_jobs) && client);
    refresh->Enable(!value);
    for (auto *pane : {&local, &remote}) pane->refresh->Enable(!value);
    cancel->Enable(value);
  }

  static wxString display_item(bool directory, const std::string &name) {
    return wxString::FromUTF8(name) + (directory ? "/" : "");
  }

  cardio::promise<void> load(std::string identity, bool refresh_remote, cardio::cancellation stop,
                             bool html = false, bool update_local = true) {
    std::optional<std::filesystem::path> directory;
    std::vector<WxLocalItem> entries;
    if (update_local) {
      directory = std::filesystem::absolute(local_path(local.address->GetValue().utf8_string()));
      entries = std::move(co_await list_wx_local_directory(*directory, stop));
    }
    auto pending = client->browse_directory_async(std::move(identity), refresh_remote, html, stop);
    auto listing = std::move(co_await pending);
    stop.throw_if_cancellation_requested();
    if (listing.resource_type != RemoteFileType::directory)
      throw std::runtime_error("Select the file and choose Download");
#ifdef __WXGTK__
    // A refresh can reorder rows. Restore selections by identity within
    // the same connection, never by the previous row number.
    std::set<std::filesystem::path> selected_files;
    std::set<std::string> selected_remote;
    if (update_local && *directory == local_directory)
      for (const auto index : local.selected()) selected_files.insert(files.at(index).path);
    if (listing.canonical_path == snapshot.canonical_path)
      for (const auto index : remote.selected()) selected_remote.insert(snapshot.entries.at(index).path);
#endif
    if (update_local) {
      local_directory = std::move(*directory);
      files = std::move(entries);
    }
    snapshot = std::move(listing);
    if (update_local) local.address->ChangeValue(wxString::FromUTF8(path_text(local_directory)));
    remote.address->ChangeValue(wxString::FromUTF8(client->display_path(snapshot.canonical_path)));
#ifdef __WXGTK__
    if (update_local) {
      local.list->DeleteAllItems();
      for (const auto &item : files) {
        append_item(*local.list, display_item(item.directory, path_text(item.path.filename())),
                    item.regular ? std::optional(item.size) : std::nullopt, item.modified);
        if (selected_files.contains(item.path))
          local.list->SetItemState(local.list->GetItemCount() - 1, wxLIST_STATE_SELECTED, wxLIST_STATE_SELECTED);
      }
    }
    remote.list->DeleteAllItems();
    for (const auto &item : snapshot.entries) {
      append_item(*remote.list, display_item(item.type == RemoteFileType::directory, item.name),
                  item.size, item.modification_time_unix_seconds);
      if (selected_remote.contains(item.path))
        remote.list->SetItemState(remote.list->GetItemCount() - 1, wxLIST_STATE_SELECTED, wxLIST_STATE_SELECTED);
    }
#else
    if (update_local) {
      local.list->Clear();
      for (const auto &item : files)
        local.list->Append(display_item(item.directory, path_text(item.path.filename())));
    }
    remote.list->Clear();
    for (const auto &item : snapshot.entries)
      remote.list->Append(display_item(item.type == RemoteFileType::directory, item.name));
#endif
  }

  cardio::promise<void> refresh_local(cardio::cancellation stop) {
    try {
      const auto directory = std::filesystem::absolute(local_path(local.address->GetValue().utf8_string()));
      auto entries = std::move(co_await list_wx_local_directory(directory, stop));
      stop.throw_if_cancellation_requested();
#ifdef __WXGTK__
      std::set<std::filesystem::path> selected;
      if (directory == local_directory)
        for (const auto index : local.selected()) selected.insert(files.at(index).path);
#endif
      local_directory = directory;
      files = std::move(entries);
      local.address->ChangeValue(wxString::FromUTF8(path_text(local_directory)));
#ifdef __WXGTK__
      local.list->DeleteAllItems();
      for (const auto &item : files) {
        append_item(*local.list, display_item(item.directory, path_text(item.path.filename())),
                    item.regular ? std::optional(item.size) : std::nullopt, item.modified);
        if (selected.contains(item.path))
          local.list->SetItemState(local.list->GetItemCount() - 1, wxLIST_STATE_SELECTED, wxLIST_STATE_SELECTED);
      }
#else
      local.list->Clear();
      for (const auto &item : files)
        local.list->Append(display_item(item.directory, path_text(item.path.filename())));
#endif
      SetStatusText(_("Local files refreshed"));
    } catch (const std::exception &error) {
      SetStatusText(wxString::FromUTF8(error.what()));
    }
    set_busy(false);
  }

#ifdef __WXGTK__
  bool dragging = false;
  bool close_after_drag = false;
  std::vector<std::string> dragged;

  bool drop(Pane &target, wxPoint point, std::vector<std::string> paths) {
    if (paths.empty() || !client || stopping || busy) return false;
    const bool send = &target == &remote;
    int flags = 0;
    const auto row = target.list->HitTest(point, flags);
    FileTransferRequest request;
    request.direction = send ? FileTransferDirection::send : FileTransferDirection::receive;
    request.source_paths = std::move(paths);
    if (send) {
      request.destination_directory = row >= 0 && snapshot.entries.at(row).type == RemoteFileType::directory
          ? snapshot.entries.at(row).path : snapshot.canonical_path;
      if (!client->path_capabilities(request.destination_directory).create_children) return false;
    } else {
      request.destination_directory = path_text(row >= 0 && files.at(row).directory
          ? files.at(row).path : local_directory);
    }
    // Let the native drag unwind before showing decisions or updating rows.
    CallAfter([this, request = std::move(request), expected = std::weak_ptr(client)] {
      if (busy || stopping || !client || client != expected.lock()) return;
      try {
        enqueue(request);
      } catch (const std::exception &error) {
        SetStatusText(wxString::FromUTF8(error.what()));
      }
    });
    return true;
  }

  cardio::promise<void> export_files(wxFileDataObject &output, const std::string &directory,
                                     wxEventLoop &loop, bool &done) {
    try {
      FileTransferRequest request;
      request.direction = FileTransferDirection::receive;
      request.source_paths = dragged;
      request.destination_directory = directory;
      queue.add(request);
      const auto stop = cancellation.get_cancellation();
      auto task = queue.run({}, stop);
      const auto result = co_await task;
      if (!result.result || result.result->outcome != FileTransferOutcome::completed ||
          result.result->skipped_items || result.result->failed_items)
        throw std::runtime_error("Cannot export all selected files");
      auto entries = co_await list_wx_local_directory(local_path(directory), stop);
      if (entries.size() != dragged.size()) throw std::runtime_error("Incomplete file export");
      for (const auto &entry : entries) output.AddFile(wxString::FromUTF8(path_text(entry.path)));
    } catch (const std::exception &error) {
      SetStatusText(wxString::FromUTF8(error.what()));
    }
    done = true;
    if (loop.IsRunning()) loop.ScheduleExit();
  }

  void drag(Pane &pane) {
    if (busy || stopping || !client || dragging) return;
    const bool send = &pane == &local;
    if (pane.selected().empty()) return;
    dragging = true;
    wxDataObjectComposite data;
    std::string directory;
    if (send) {
      auto *items = new wxFileDataObject();
      for (const auto index : pane.selected()) items->AddFile(wxString::FromUTF8(path_text(files.at(index).path)));
      data.Add(items);
    } else {
      for (const auto index : pane.selected()) dragged.push_back(snapshot.entries.at(index).path);
      auto *marker = new wxCustomDataObject(pane_format());
      marker->SetData(1, "1");
      data.Add(marker, true);
      data.Add(new ExportedFiles([this, &directory](wxFileDataObject &output) {
        directory = (std::filesystem::path(g_get_user_runtime_dir()) / "elder-terms-drop-XXXXXX").string();
        if (!g_mkdtemp(directory.data())) {
          directory.clear();
          SetStatusText(_("Could not create the temporary download folder"));
          return;
        }
        cancellation = cardio::cancellation_source();
        set_busy(true);
        wxEventLoop loop;
        bool done = false;
        auto task = export_files(output, directory, loop, done);
        if (!done) loop.Run();
        set_busy(false);
      }));
    }
    wxDropSource source(data, pane.list);
    const auto result = source.DoDragDrop(wxDrag_CopyOnly);
    // A file manager may read URIs after acknowledging a drop. Keep those
    // exports in the user's session directory, as the original file UI does.
    if (!directory.empty() && result != wxDragCopy)
      cardio::fire_and_forget(remove_failed_export({directory}));
    dragged.clear();
    dragging = false;
    if (close_after_drag) CallAfter([this] { Close(); });
  }

  void install_drops() {
    local.list->SetDropTarget(new DownloadTarget([this](wxPoint point) {
      return drop(local, point, dragged);
    }));
    remote.list->SetDropTarget(new UploadTarget([this](wxPoint point, const wxArrayString &names) {
      std::vector<std::string> paths;
      for (const auto &name : names) paths.push_back(name.utf8_string());
      return drop(remote, point, std::move(paths));
    }));
    for (auto *pane : {&local, &remote})
      pane->list->Bind(wxEVT_LIST_BEGIN_DRAG, [this, pane](wxListEvent &) { drag(*pane); });
  }

  void enqueue(const FileTransferRequest &request) {
    queue.add(request);
    const bool send = request.direction == FileTransferDirection::send;
    uploading = send || (busy && uploading);
    if (busy) return;
    accepting_jobs = true;
    launch(send ? Action::upload : Action::download, {}, Mode::normal);
  }

  enum class ItemAction { folder, rename, remove, hash };

  cardio::promise<void> manage(ItemAction action, bool server, std::vector<std::string> paths, std::string target) {
    const auto stop = cancellation.get_cancellation();
    const auto side = server ? FileTransferEndpoint::remote : FileTransferEndpoint::local;
    try {
      if (action == ItemAction::hash) {
        auto pending = server ? calculate_ssh_file_hashes_async(options.hash_transport(), paths.front(), stop)
                                    : calculate_local_file_hashes_async(paths.front(), stop);
        const auto hashes = co_await pending;
        stop.throw_if_cancellation_requested();
        wxMessageBox(wxString::FromUTF8("MD5: " + hashes.md5 + "\nSHA-1: " + hashes.sha1 +
                     "\nSHA-256: " + hashes.sha256), _("File hash values"), wxOK | wxICON_INFORMATION, this);
      } else {
        if (action == ItemAction::folder)
          co_await create_file_transfer_directory_async(client, side, target, stop);
        else if (action == ItemAction::rename)
          co_await rename_file_transfer_item_async(client, side, paths.front(), target, stop);
        else co_await delete_file_transfer_items_async(client, side, std::move(paths), stop);
        co_await load(snapshot.canonical_path, server, stop);
      }
      SetTitle(service + " - elder-terms");
      SetStatusText(_("Completed"));
    } catch (const std::exception &error) {
      SetTitle((stop.is_cancellation_requested() ? _("Canceled") : _("Transfer failed")) + " - " + service);
      SetStatusText(wxString::FromUTF8(error.what()));
    }
    if (stop.is_cancellation_requested()) co_await release_client();
    set_busy(false);
  }

  void context_menu(Pane &pane) {
    if (busy || stopping || !client) return;
    const bool server = &pane == &remote;
    const bool web = server && (service == "HTTP" || service == "HTTPS");
    const auto selection = pane.selected();
    const bool single = selection.size() == 1;
    const bool regular = single && (server ? snapshot.entries.at(selection.front()).type == RemoteFileType::regular
                                            : files.at(selection.front()).regular);
    std::vector<std::string> paths;
    bool mutable_items = !selection.empty();
    for (const auto index : selection) {
      paths.push_back(server ? snapshot.entries.at(index).path : path_text(files.at(index).path));
      if (server && !client->path_capabilities(paths.back()).modify) mutable_items = false;
    }
    wxMenu menu;
    const auto add = [&menu](const wxString &label, bool enabled) {
      auto *item = menu.Append(wxID_ANY, label);
      item->Enable(enabled);
      return item->GetId();
    };
    const auto primary = append_wx_transfer_primary_menu(menu, server, web, !selection.empty(), single);
    menu.AppendSeparator();
    const int hash = !server || options.hash_transport ? add(wx_menu_label(_("Calculate Hash Values"), 'H'), regular) : wxID_NONE;
    const int open_directory = !server ? add(single && files.at(selection.front()).directory
        ? wx_menu_label(_("Open this directory"), 'O') : wx_menu_label(_("Open containing directory"), 'O'), single) : wxID_NONE;
    const int folder = add(wx_menu_label(_("New folder"), 'N'), !server || client->path_capabilities(snapshot.canonical_path).create_children);
    const int rename = add(wx_menu_label(_("Rename"), 'R'), single && mutable_items);
    const int remove = add(wx_menu_label(_("Delete"), 'D'), mutable_items);
    const int choice = pane.list->GetPopupMenuSelectionFromUser(menu);
    if (choice == wxID_NONE || stopping || busy || !client) return;
    try {
      if (choice == open_directory) {
        const auto &entry = files.at(selection.front());
        const auto path = entry.directory ? entry.path : entry.path.parent_path();
        if (!wxLaunchDefaultApplication(wxString::FromUTF8(path_text(path))))
          SetStatusText(_("Cannot open directory"));
        return;
      }
      if (choice == primary.transfer) {
        start(server ? Action::download : Action::upload);
        return;
      }
      if (choice == primary.expand) {
        start(Action::refresh, paths.front(), Mode::html);
        return;
      }
      if (choice == primary.receive_file) {
        start(Action::download, {}, Mode::file);
        return;
      }
      std::string target;
      if (choice == folder || choice == rename) {
        wxString name;
        if (choice == rename)
          name = wxString::FromUTF8(server ? snapshot.entries.at(selection.front()).name :
              path_text(files.at(selection.front()).path.filename()));
        wxTextEntryDialog dialog(this, _("Name"), choice == folder ? _("New folder") : _("Rename"), name);
        if (dialog.ShowModal() != wxID_OK || stopping) return;
        const auto value = dialog.GetValue().utf8_string();
        if (value.empty() || value == "." || value == ".." || value.find('/') != std::string::npos)
          throw std::invalid_argument("Enter a single file or folder name");
        target = server ? client->child_path(snapshot.canonical_path, value) :
                          path_text(local_directory / local_path(value));
      } else if (choice == remove) {
        wxString message = _("The following items will be permanently deleted:");
        for (const auto &path : paths)
          message += "\n" + wxString::FromUTF8(server ? client->display_path(path) : path);
        message += "\n\n" + _("Directories and their contents will be deleted. This cannot be undone.");
        wxMessageDialog dialog(this, message, _("Delete"), wxYES_NO | wxNO_DEFAULT | wxICON_WARNING);
        dialog.SetYesNoLabels(_("Delete"), _("Cancel"));
        if (dialog.ShowModal() != wxID_YES || stopping) return;
      } else if (choice != hash) return;
      const auto operation_type = choice == hash ? ItemAction::hash : choice == folder ? ItemAction::folder :
                                  choice == rename ? ItemAction::rename : ItemAction::remove;
      cancellation = cardio::cancellation_source();
      set_busy(true);
      SetTitle(_("Working") + " - " + service);
      operation.emplace(manage(operation_type, server, std::move(paths), std::move(target)));
    } catch (const std::exception &error) {
      SetStatusText(wxString::FromUTF8(error.what()));
    }
  }

  FileTransferRequest selected_request(bool send, Mode mode) const {
    FileTransferRequest request;
    request.direction = send ? FileTransferDirection::send : FileTransferDirection::receive;
    request.destination_directory = send ? snapshot.canonical_path : path_text(local_directory);
    const auto source = (send ? local : remote).selected();
    if (source.empty()) throw std::invalid_argument("Select one or more files or directories");
    for (const auto index : source)
      request.source_paths.push_back(send ? path_text(files.at(index).path) : snapshot.entries.at(index).path);
    request.receive_as_file = mode == Mode::file;
    if (mode == Mode::selected_folder) {
      const auto targets = (send ? remote : local).selected();
      if (targets.size() != 1 || (send ? snapshot.entries.at(targets.front()).type != RemoteFileType::directory
                                      : !files.at(targets.front()).directory))
        throw std::invalid_argument("Select one destination folder");
      request.destination_directory = send ? snapshot.entries.at(targets.front()).path
                                           : path_text(files.at(targets.front()).path);
    }
    return request;
  }

  cardio::promise<void> copy_file(bool, cardio::cancellation stop) {
    auto report = [this, previous = std::uint64_t{0}](const FileTransferProgress &state) mutable {
      if (state.transferred_bytes != previous) {
        previous = state.transferred_bytes;
        if (caption.receive) caption.receive();
      }
      if (state.total_bytes && *state.total_bytes) {
        const auto ratio = std::min(1.0, static_cast<double>(state.transferred_bytes) / *state.total_bytes);
        progress->SetValue(static_cast<int>(ratio * 1000));
      } else progress->Pulse();
      SetStatusText(wxString::FromUTF8(state.current_path + "  " + std::to_string(state.transferred_bytes)) +
                    _(" bytes"));
    };
    auto pending = queue.run(report, stop);
    const auto last = co_await pending;
    accepting_jobs = false;
    if (!last.result) throw std::runtime_error("Transfer stopped");
    const auto &result = *last.result;
    if (result.outcome == FileTransferOutcome::cancelled) throw cardio::canceled_exception();
    if (result.outcome == FileTransferOutcome::failed)
      throw std::runtime_error(result.failures.empty() ? "Transfer failed" : result.failures.front().message);
    summary = wxString::Format(_("Completed: %llu    Skipped: %llu    Failed: %llu"),
        static_cast<unsigned long long>(result.succeeded_items),
        static_cast<unsigned long long>(result.skipped_items),
        static_cast<unsigned long long>(result.failed_items));
    progress->SetValue(0);
    progress->SetValue(1000);
  }
#else
  cardio::promise<void> copy_file(bool send, cardio::cancellation stop) {
    std::filesystem::path path;
    std::string identity;
    std::optional<std::uint64_t> total;
    if (send) {
      const int index = local.list->GetSelection();
      if (index == wxNOT_FOUND || !files.at(index).regular)
        throw std::runtime_error("Select a local regular file");
      path = files.at(index).path;
      total = files.at(index).size;
      identity = client->child_path(snapshot.canonical_path, path_text(path.filename()));
    } else {
      const int index = remote.list->GetSelection();
      if (index == wxNOT_FOUND || (snapshot.entries.at(index).type != RemoteFileType::regular &&
          snapshot.entries.at(index).type != RemoteFileType::unresolved))
        throw std::runtime_error("Select a remote regular file");
      const auto &entry = snapshot.entries.at(index);
      path = local_directory / download_filename(client->local_filename(entry));
      identity = entry.path;
      total = entry.size;
    }
    auto job = run_wx_transfer_job(client, send, path, identity, total,
        [this, total, send](std::uint64_t count) {
          if (total && *total) {
            const auto fraction = std::min(1.0, static_cast<double>(count) / *total);
            // Buffered uploads can still be awaiting a server response.
            progress->SetValue(static_cast<int>(fraction * 990));
          } else progress->Pulse();
          if (send && total && count == *total)
            SetStatusText(_("Waiting for the server to confirm the upload"));
          else
            SetStatusText(wxString::Format(send ? _("%llu bytes read for upload") :
                _("%llu bytes downloaded"), static_cast<unsigned long long>(count)));
        }, stop);
    co_await job;
    progress->SetValue(1000);
  }

#endif

  cardio::promise<void> release_client() {
#ifdef __WXGTK__
    queue.disconnect(stopping);
    remote.list->DeleteAllItems();
    snapshot = {};
#endif
    auto previous = std::exchange(client, {});
    if (previous && options.stop) {
      try { co_await options.stop(previous); }
      catch (const std::exception &error) { SetStatusText(wxString::FromUTF8(error.what())); }
    }
  }

  cardio::promise<void> execute(Action action, std::optional<std::string> identity, Mode mode = Mode::normal) {
    const auto stop = cancellation.get_cancellation();
    bool committed = false;
    bool reconnect = false;
    try {
      const bool opening = !client;
      if (opening) {
        auto connecting = open(stop);
        client = co_await connecting;
        if (!client) throw std::runtime_error("File service unavailable");
#ifdef __WXGTK__
        queue.attach(client, service.utf8_string());
#endif
      }
      if (action == Action::refresh || action == Action::refresh_remote) {
        if (!identity) identity = co_await client->resolve_input_path_async(
            remote.address->GetValue().utf8_string(), stop);
        // Identities belong to one connection. Reopening the same export can
        // produce a different identity even when the path has not changed.
        const auto previous = opening ? std::string() : snapshot.canonical_path;
        co_await load(*identity, !previous.empty(), stop, mode == Mode::html,
                      action == Action::refresh);
        if (!previous.empty() && previous != snapshot.canonical_path)
          SetTitle(remote.address->GetValue() + " - " + service);
        else SetTitle(service + " - elder-terms");
        SetStatusText(_("Double-click a directory to open it. Transfers create new files."));
      } else {
        co_await copy_file(action == Action::upload, stop);
        committed = true;
        // A download leaves the remote directory intact. In particular, a
        // second GET of a read-only page can fail after a successful transfer.
#ifdef __WXGTK__
        co_await load(snapshot.canonical_path, uploading, stop);
#else
        co_await load(snapshot.canonical_path, action == Action::upload, stop);
#endif
        SetTitle((action == Action::upload ? _("Uploaded") : _("Downloaded")) + " - " + service);
#ifdef __WXGTK__
        SetStatusText(summary);
#else
        SetStatusText(_("Transfer complete"));
#endif
      }
    } catch (const std::exception &error) {
      // A canceled request may have left a partial reply on the channel.
      // Refresh opens a fresh channel on the same authenticated connection.
      const auto *remote_error = dynamic_cast<const RemoteFileError *>(&error);
      const bool canceled = stop.is_cancellation_requested() ||
                            (action != Action::refresh && dynamic_cast<const cardio::canceled_exception *>(&error));
      reconnect = canceled || (remote_error && remote_error->connection_lost) ||
                  action == Action::refresh || action == Action::refresh_remote || committed;
      if (committed) {
        SetTitle(_("Refresh failed") + " - " + service);
        SetStatusText(_("Transfer complete. Cannot refresh the list. ") + wxString::FromUTF8(error.what()));
      } else if (canceled) {
        SetTitle(_("Canceled") + " - " + service);
        SetStatusText(_("Transfer canceled"));
      } else {
        SetTitle(_("Transfer failed") + " - " + service);
        SetStatusText(wxString::FromUTF8(error.what()));
      }
    }
    accepting_jobs = false;
    if (reconnect) co_await release_client();
    set_busy(false);
  }

  void start(Action action, std::optional<std::string> identity = {}, Mode mode = Mode::normal) {
    if (stopping || (busy && (!accepting_jobs || action == Action::refresh ||
        action == Action::refresh_local || action == Action::refresh_remote))) return;
    if (action != Action::refresh && action != Action::refresh_local &&
        action != Action::refresh_remote && (!client ||
        path_text(local_directory) != local.address->GetValue().utf8_string() ||
        client->display_path(snapshot.canonical_path) != remote.address->GetValue().utf8_string())) {
      SetStatusText(_("Refresh the lists after editing a directory."));
      return;
    }
    if (action == Action::upload && !client->path_capabilities(snapshot.canonical_path).create_children) return;
#ifdef __WXGTK__
    if (action == Action::upload || action == Action::download) {
      try {
        enqueue(selected_request(action == Action::upload, mode));
      } catch (const std::exception &error) {
        SetStatusText(wxString::FromUTF8(error.what()));
        return;
      }
      return;
    }
#endif
    launch(action, std::move(identity), mode);
  }

  void launch(Action action, std::optional<std::string> identity, Mode mode) {
    cancellation = cardio::cancellation_source();
    set_busy(true);
    progress->SetValue(0);
    SetTitle(_("Working") + " - " + service);
    SetStatusText(action == Action::refresh || action == Action::refresh_local ||
        action == Action::refresh_remote ? _("Reading directories") : _("Transferring file"));
    if (action == Action::refresh_local)
      operation.emplace(refresh_local(cancellation.get_cancellation()));
    else
      operation.emplace(execute(action, std::move(identity), mode));
  }

  void add_pane(wxPanel &panel, Pane &pane, const wxString &label) {
    auto *content = new wxBoxSizer(wxVERTICAL);
    const auto gap = FromDIP(6);
    content->Add(new wxStaticText(&panel, wxID_ANY, label), 0, wxBOTTOM, gap);
    auto *path = new wxBoxSizer(wxHORIZONTAL);
    pane.address = new wxTextCtrl(&panel, wxID_ANY, ".", wxDefaultPosition, wxDefaultSize,
                                  wxTE_PROCESS_ENTER);
    pane.address->SetName(&pane == &local ? "transfer-local-path" : "transfer-remote-path");
    pane.up = new wxButton(&panel, wxID_ANY, _("Up"), wxDefaultPosition, wxDefaultSize, wxBU_EXACTFIT);
    pane.refresh = new wxButton(&panel, wxID_ANY, _("Refresh"), wxDefaultPosition, wxDefaultSize, wxBU_EXACTFIT);
    pane.refresh->SetName(&pane == &local ? "transfer-local-refresh" : "transfer-remote-refresh");
    path->Add(pane.address, 1, wxALIGN_CENTER_VERTICAL);
    path->Add(pane.up, 0, wxLEFT, gap);
    path->Add(pane.refresh, 0, wxLEFT, gap);
    content->Add(path, 0, wxEXPAND | wxBOTTOM, gap);
#ifdef __WXGTK__
    pane.list = new wxListCtrl(&panel, wxID_ANY, wxDefaultPosition, wxDefaultSize, wxLC_REPORT);
    pane.list->SetName(&pane == &local ? "transfer-local-files" : "transfer-remote-files");
    pane.list->AppendColumn(_("Name"), wxLIST_FORMAT_LEFT, FromDIP(180));
    pane.list->AppendColumn(_("Size"), wxLIST_FORMAT_RIGHT, FromDIP(90));
    pane.list->AppendColumn(_("Modified"), wxLIST_FORMAT_LEFT, FromDIP(155));
#else
    pane.list = new wxListBox(&panel, wxID_ANY);
#endif
    content->Add(pane.list, 1, wxEXPAND);
    panel.SetSizer(content);
    panel.GetSizer()->SetMinSize(FromDIP(wxSize(220, 150)));
    pane.address->Bind(wxEVT_TEXT_ENTER, [this](wxCommandEvent &) { start(Action::refresh); });
    pane.refresh->Bind(wxEVT_BUTTON, [this, &pane](wxCommandEvent &) {
      start(&pane == &local ? Action::refresh_local : Action::refresh_remote);
    });
    pane.up->Bind(wxEVT_BUTTON, [this, &pane](wxCommandEvent &) {
      if (busy || !client) return;
      if (&pane == &remote) start(Action::refresh, client->parent_path(snapshot.canonical_path));
      else {
        local.address->ChangeValue(wxString::FromUTF8(path_text(local_directory.parent_path())));
        start(Action::refresh, snapshot.canonical_path);
      }
    });
#ifdef __WXGTK__
    pane.list->Bind(wxEVT_CONTEXT_MENU, [this, &pane](wxContextMenuEvent &) { context_menu(pane); });
    pane.list->Bind(wxEVT_LIST_ITEM_ACTIVATED, [this, &pane](wxListEvent &event) {
      const auto index = event.GetIndex();
#else
    pane.list->Bind(wxEVT_LISTBOX_DCLICK, [this, &pane](wxCommandEvent &event) {
      const int index = event.GetSelection();
#endif
      if (busy || !client || index == wxNOT_FOUND) return;
      if (&pane == &remote) {
        const auto &entry = snapshot.entries.at(index);
        if (entry.type == RemoteFileType::directory || entry.type == RemoteFileType::unresolved)
          start(Action::refresh, entry.path);
      } else {
        const auto &entry = files.at(index);
        if (entry.directory) {
          local.address->ChangeValue(wxString::FromUTF8(path_text(entry.path)));
          start(Action::refresh, snapshot.canonical_path);
        }
      }
    });
  }

public:
  WxTransferWindow(const std::string &name, OpenFileService factory, TransferWindowOptions initial)
      : wxFrame(nullptr, wxID_ANY, wxString::FromUTF8(name)), service(wxString::FromUTF8(name)),
        options(std::move(initial)), open(std::move(factory)) {
#ifdef __WXGTK__
    caption = create_file_caption(*this);
#endif
    auto *panel = new wxPanel(this);
#ifdef __WXGTK__
    surface = panel;
    auto *frame = new wxBoxSizer(wxVERTICAL);
    frame->Add(surface, 1, wxEXPAND | wxLEFT | wxRIGHT | wxBOTTOM);
    SetSizer(frame);
#endif
    auto *content = new wxBoxSizer(wxVERTICAL);
#ifdef __WXGTK__
    auto *history_split = new wxSplitterWindow(panel, wxID_ANY, wxDefaultPosition, wxDefaultSize,
        wxSP_LIVE_UPDATE | wxSP_3D);
    history_split->SetName("transfer-history-split");
    history_split->SetMinimumPaneSize(FromDIP(90));
    history_split->SetSashGravity(0.7);
    auto *browser = new wxPanel(history_split);
    auto *browser_content = new wxBoxSizer(wxVERTICAL);
    auto *sides = new wxSplitterWindow(browser, wxID_ANY, wxDefaultPosition, wxDefaultSize,
        wxSP_LIVE_UPDATE | wxSP_3D);
    sides->SetName("transfer-sides");
    sides->SetMinimumPaneSize(FromDIP(160));
    sides->SetSashGravity(0.5);
    auto *local_panel = new wxPanel(sides);
    auto *remote_panel = new wxPanel(sides);
    add_pane(*local_panel, local, _("Local"));
    add_pane(*remote_panel, remote, _("Remote"));
    sides->SplitVertically(local_panel, remote_panel);
    browser_content->Add(sides, 1, wxEXPAND);
#else
    auto *columns = new wxBoxSizer(wxHORIZONTAL);
    auto *local_panel = new wxPanel(panel);
    auto *remote_panel = new wxPanel(panel);
    add_pane(*local_panel, local, _("Local"));
    add_pane(*remote_panel, remote, _("Remote"));
    columns->Add(local_panel, 1, wxEXPAND);
    columns->Add(remote_panel, 1, wxEXPAND);
#endif
#ifdef __WXGTK__
    install_drops();
#endif
    if (!options.local_directory.empty())
      local.address->ChangeValue(wxString::FromUTF8(options.local_directory));
    if (!options.remote_directory.empty())
      remote.address->ChangeValue(wxString::FromUTF8(options.remote_directory));
#ifdef __WXGTK__
    content->Add(history_split, 1, wxEXPAND);
#else
    content->Add(columns, 1, wxEXPAND);
#endif
    const auto gap = FromDIP(6);
    auto *bar = new wxBoxSizer(wxHORIZONTAL);
#ifdef __WXGTK__
    auto *controls_parent = browser;
#else
    auto *controls_parent = panel;
#endif
    upload = new wxButton(controls_parent, wxID_ANY, _("Upload"));
    download = new wxButton(controls_parent, wxID_ANY, _("Download"));
    refresh = new wxButton(controls_parent, wxID_REFRESH);
    cancel = new wxButton(controls_parent, wxID_CANCEL);
    for (auto *button : {upload, download, refresh, cancel}) bar->Add(button, 0, wxALL, gap);
    progress = new wxGauge(controls_parent, wxID_ANY, 1000);
#ifdef __WXGTK__
    browser_content->Add(bar, 0, wxALIGN_CENTER);
    browser_content->Add(progress, 0, wxEXPAND | wxALL, gap);
    browser->SetSizer(browser_content);
    history_split->SplitHorizontally(browser, queue.create_history(history_split));
    queue.set_retry_action([this](const FileTransferRequest &request) { enqueue(request); });
#else
    content->Add(bar, 0, wxALIGN_CENTER);
    content->Add(progress, 0, wxEXPAND | wxALL, gap);
#endif
    panel->SetSizer(content);
    auto *menu = new wxMenu();
    auto command = [this, menu](wxButton *button, const wxString &label, auto callback) {
      auto *item = menu->Append(wxID_ANY, label);
      Bind(wxEVT_MENU, callback, item->GetId());
      if (button) button->Bind(wxEVT_BUTTON, callback);
    };
    command(nullptr, _("Local files\tCtrl+1"), [this](wxCommandEvent &) { local.list->SetFocus(); });
    command(nullptr, _("Remote files\tCtrl+2"), [this](wxCommandEvent &) { remote.list->SetFocus(); });
    command(nullptr, _("Remote directory\tCtrl+L"), [this](wxCommandEvent &) {
      if (!busy) {
        remote.address->SetFocus();
        remote.address->SelectAll();
      }
    });
    command(upload, _("Upload\tCtrl+U"), [this](wxCommandEvent &) { start(Action::upload); });
    command(download, _("Download\tCtrl+D"), [this](wxCommandEvent &) { start(Action::download); });
#ifdef __WXGTK__
    command(nullptr, _("Transfers\tCtrl+J"), [this](wxCommandEvent &) { queue.show(); });
    command(nullptr, _("Upload to selected folder"), [this](wxCommandEvent &) { start(Action::upload, {}, Mode::selected_folder); });
    command(nullptr, _("Download to selected folder"), [this](wxCommandEvent &) { start(Action::download, {}, Mode::selected_folder); });
#endif
    command(refresh, _("Refresh\tF5"), [this](wxCommandEvent &) { start(Action::refresh); });
    command(cancel, _("Cancel\tCtrl+K"), [this](wxCommandEvent &) {
      if (busy) (void)cancellation.cancel();
    });
    command(nullptr, _("Close\tCtrl+W"), [this](wxCommandEvent &) { Close(); });
    auto *menus = new wxMenuBar();
    menus->Append(menu, _("Transfer"));
#ifdef __WXGTK__
    auto *application = new wxMenu();
    auto *settings = application->Append(wxID_PREFERENCES, _("Settings") + "\tCtrl+,");
    settings->Enable(static_cast<bool>(options.profile));
    Bind(wxEVT_MENU, [this](wxCommandEvent &) { edit_settings(); }, settings->GetId());
    auto *about = application->Append(wxID_ABOUT, _("About elder-terms"));
    Bind(wxEVT_MENU, [this](wxCommandEvent &) {
      wxMessageBox("elder-terms\n" + wxString::Format(_("Version %s"), application_version()),
          _("About elder-terms"), wxOK | wxICON_INFORMATION, this);
    }, about->GetId());
    menus->Append(application, _("Application"));
#endif
    SetMenuBar(menus);
    CreateStatusBar();
#ifdef __WXGTK__
    apply_appearance();
#endif
    Bind(wxEVT_CLOSE_WINDOW, [this](wxCloseEvent &) {
      if (stopping) return;
#ifdef __WXGTK__
      if (dragging) {
        close_after_drag = true;
        if (busy) (void)cancellation.cancel();
        return;
      }
#endif
      if (options.closed) {
        closing.emplace(shutdown());
        return;
      }
      Hide();
      if (busy) (void)cancellation.cancel();
    });
    SetMinClientSize(FromDIP(wxSize(520, 280)));
#ifdef __WXGTK__
    SetClientSize(FromDIP(wxSize(960, 480)));
#else
    SetClientSize(FromDIP(wxSize(760, 440)));
#endif
  }

  void present() {
    if (stopping) return;
    const bool refresh_needed = !IsShown();
    Show();
    Raise();
    if (options.closed) wxTheApp->SetTopWindow(this);
    if (refresh_needed) CallAfter([this] { if (IsShown()) start(Action::refresh); });
  }

  cardio::promise<void> shutdown() {
    stopping = true;
#ifdef __WXGTK__
    if (editor) editor->Destroy();
#endif
    Hide();
    if (busy) (void)cancellation.cancel();
    if (operation) co_await *operation;
    operation.reset();
    co_await release_client();
    open = {};
    if (options.closed) options.closed();
    Destroy();
  }
};

void show_transfer_window(WxTransferWindow *&window, const std::string &service, OpenFileService open,
                          TransferWindowOptions options) {
  if (!window) window = new WxTransferWindow(service, std::move(open), std::move(options));
  window->present();
}

cardio::promise<void> stop_transfer_window(WxTransferWindow *&window) {
  return window ? std::exchange(window, nullptr)->shutdown() : cardio::resolved();
}

}
