// elder-terms: A terminal application, inspired by personal computing in the 1990s.
// Copyright (c) Kouji Matsui. (@kekyo@mi.kekyo.net)
// Under MIT.
// https://github.com/kekyo/elder-terms/

#include "wx-transfer-window.h"
#include "wx-transfer-job.h"

#include <algorithm>
#include <filesystem>
#include <utility>
#include <wx/button.h>
#include <wx/frame.h>
#include <wx/gauge.h>
#include <wx/listbox.h>
#include <wx/menu.h>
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

class WxTransferWindow final : public wxFrame {
  enum class Action { refresh, upload, download };
  struct Pane {
    wxTextCtrl *address = nullptr;
    wxListBox *list = nullptr;
    wxButton *up = nullptr;
  };
  const wxString service;
  OpenFileService open;
  std::shared_ptr<RemoteFileClient> client;
  Pane local;
  Pane remote;
  std::filesystem::path local_directory;
  std::vector<std::filesystem::directory_entry> files;
  RemoteDirectorySnapshot snapshot;
  wxGauge *progress;
  wxButton *upload;
  wxButton *download;
  wxButton *refresh;
  wxButton *cancel;
  std::optional<cardio::promise<void>> operation;
  cardio::cancellation_source cancellation;
  bool busy = false;
  bool stopping = false;

  void set_busy(bool value) {
    busy = value;
    for (auto *pane : {&local, &remote}) {
      pane->list->Enable(!value);
      pane->up->Enable(!value && client);
      pane->address->Enable(!value);
    }
    upload->Enable(!value && client && client->capabilities().write_operations);
    download->Enable(!value && client);
    refresh->Enable(!value);
    cancel->Enable(value);
  }

  static wxString display_item(bool directory, const std::string &name) {
    return wxString::FromUTF8(name) + (directory ? "/" : "");
  }

  cardio::promise<void> load(std::string identity, cardio::cancellation stop) {
    auto directory = std::filesystem::absolute(local_path(local.address->GetValue().utf8_string()));
    std::vector<std::filesystem::directory_entry> entries;
    for (const auto &entry : std::filesystem::directory_iterator(directory)) {
      stop.throw_if_cancellation_requested();
      entries.emplace_back(entry);
    }
    std::sort(entries.begin(), entries.end(), [](const auto &a, const auto &b) {
      return a.path() < b.path();
    });
    auto pending = client->browse_directory_async(std::move(identity), true, false, stop);
    auto listing = std::move(co_await pending);
    stop.throw_if_cancellation_requested();
    local_directory = std::move(directory);
    files = std::move(entries);
    snapshot = std::move(listing);
    local.address->ChangeValue(wxString::FromUTF8(path_text(local_directory)));
    remote.address->ChangeValue(wxString::FromUTF8(client->display_path(snapshot.canonical_path)));
    local.list->Clear();
    for (const auto &item : files) {
      std::error_code error;
      const bool directory_entry = std::filesystem::is_directory(item.symlink_status(error));
      local.list->Append(display_item(directory_entry, path_text(item.path().filename())));
    }
    remote.list->Clear();
    for (const auto &item : snapshot.entries)
      remote.list->Append(display_item(item.type == RemoteFileType::directory, item.name));
  }

  cardio::promise<void> copy_file(bool send, cardio::cancellation stop) {
    std::filesystem::path path;
    std::string identity;
    std::optional<std::uint64_t> total;
    if (send) {
      const int index = local.list->GetSelection();
      if (index == wxNOT_FOUND || !std::filesystem::is_regular_file(files.at(index).symlink_status()))
        throw std::runtime_error("Select a local regular file");
      path = files.at(index).path();
      total = files.at(index).file_size();
      identity = client->child_path(snapshot.canonical_path, path_text(path.filename()));
    } else {
      const int index = remote.list->GetSelection();
      if (index == wxNOT_FOUND || snapshot.entries.at(index).type != RemoteFileType::regular)
        throw std::runtime_error("Select a remote regular file");
      const auto &entry = snapshot.entries.at(index);
      path = local_directory / download_filename(client->local_filename(entry));
      identity = entry.path;
      total = entry.size;
    }
    auto job = run_wx_transfer_job(client, send, path, identity, total,
        [this, total](std::uint64_t count) {
          if (total && *total) {
            const auto fraction = std::min(1.0, static_cast<double>(count) / *total);
            progress->SetValue(static_cast<int>(fraction * 1000));
          } else progress->Pulse();
          SetStatusText(wxString::Format(_("%llu bytes transferred"),
                                         static_cast<unsigned long long>(count)));
        }, stop);
    co_await job;
    progress->SetValue(1000);
  }

  cardio::promise<void> execute(Action action, std::optional<std::string> identity) {
    const auto stop = cancellation.get_cancellation();
    bool committed = false;
    try {
      if (!client) {
        auto connecting = open(stop);
        client = co_await connecting;
        if (!client) throw std::runtime_error("File service unavailable");
      }
      if (action == Action::refresh) {
        if (!identity) identity = co_await client->resolve_input_path_async(
            remote.address->GetValue().utf8_string(), stop);
        co_await load(*identity, stop);
        SetTitle(service + " - elder-terms");
        SetStatusText(_("Double-click a directory to open it. Transfers create new files."));
      } else {
        co_await copy_file(action == Action::upload, stop);
        committed = true;
        co_await load(snapshot.canonical_path, stop);
        SetTitle((action == Action::upload ? _("Uploaded") : _("Downloaded")) + " - " + service);
        SetStatusText(_("Transfer complete"));
      }
    } catch (const std::exception &error) {
      // A canceled request may have left a partial reply on the channel.
      // Refresh opens a fresh channel on the same authenticated connection.
      const auto *remote_error = dynamic_cast<const RemoteFileError *>(&error);
      if (stop.is_cancellation_requested() || (remote_error && remote_error->connection_lost) ||
          action == Action::refresh || committed)
        client.reset();
      if (committed) {
        SetTitle(_("Refresh failed") + " - " + service);
        SetStatusText(_("Transfer complete. Cannot refresh the list. ") + wxString::FromUTF8(error.what()));
      } else if (stop.is_cancellation_requested()) {
        SetTitle(_("Canceled") + " - " + service);
        SetStatusText(_("Transfer canceled"));
      } else {
        SetTitle(_("Transfer failed") + " - " + service);
        SetStatusText(wxString::FromUTF8(error.what()));
      }
    }
    set_busy(false);
  }

  void start(Action action, std::optional<std::string> identity = {}) {
    if (busy || stopping) return;
    if (action != Action::refresh && (!client ||
        path_text(local_directory) != local.address->GetValue().utf8_string() ||
        client->display_path(snapshot.canonical_path) != remote.address->GetValue().utf8_string())) {
      SetStatusText(_("Refresh the lists after editing a directory."));
      return;
    }
    if (action == Action::upload && !client->capabilities().write_operations) return;
    cancellation = cardio::cancellation_source();
    set_busy(true);
    progress->SetValue(0);
    SetTitle(_("Working") + " - " + service);
    SetStatusText(action == Action::refresh ? _("Reading directories") : _("Transferring file"));
    operation.emplace(execute(action, std::move(identity)));
  }

  void add_pane(wxPanel &panel, wxBoxSizer &columns, Pane &pane, const wxString &label) {
    auto *content = new wxBoxSizer(wxVERTICAL);
    const auto gap = FromDIP(6);
    content->Add(new wxStaticText(&panel, wxID_ANY, label), 0, wxBOTTOM, gap);
    auto *path = new wxBoxSizer(wxHORIZONTAL);
    pane.address = new wxTextCtrl(&panel, wxID_ANY, ".", wxDefaultPosition, wxDefaultSize,
                                  wxTE_PROCESS_ENTER);
    pane.up = new wxButton(&panel, wxID_ANY, _("Up"), wxDefaultPosition, wxDefaultSize, wxBU_EXACTFIT);
    path->Add(pane.address, 1, wxALIGN_CENTER_VERTICAL);
    path->Add(pane.up, 0, wxLEFT, gap);
    content->Add(path, 0, wxEXPAND | wxBOTTOM, gap);
    pane.list = new wxListBox(&panel, wxID_ANY);
    content->Add(pane.list, 1, wxEXPAND);
    columns.Add(content, 1, wxEXPAND | wxALL, gap);
    pane.address->Bind(wxEVT_TEXT_ENTER, [this](wxCommandEvent &) { start(Action::refresh); });
    pane.up->Bind(wxEVT_BUTTON, [this, &pane](wxCommandEvent &) {
      if (busy || !client) return;
      if (&pane == &remote) start(Action::refresh, client->parent_path(snapshot.canonical_path));
      else {
        local.address->ChangeValue(wxString::FromUTF8(path_text(local_directory.parent_path())));
        start(Action::refresh, snapshot.canonical_path);
      }
    });
    pane.list->Bind(wxEVT_LISTBOX_DCLICK, [this, &pane](wxCommandEvent &event) {
      const int index = event.GetSelection();
      if (busy || !client || index == wxNOT_FOUND) return;
      if (&pane == &remote) {
        const auto &entry = snapshot.entries.at(index);
        if (entry.type == RemoteFileType::directory) start(Action::refresh, entry.path);
      } else {
        const auto &entry = files.at(index);
        std::error_code error;
        if (std::filesystem::is_directory(entry.symlink_status(error))) {
          local.address->ChangeValue(wxString::FromUTF8(path_text(entry.path())));
          start(Action::refresh, snapshot.canonical_path);
        }
      }
    });
  }

public:
  WxTransferWindow(const std::string &name, OpenFileService factory)
      : wxFrame(nullptr, wxID_ANY, wxString::FromUTF8(name)), service(wxString::FromUTF8(name)),
        open(std::move(factory)) {
    auto *panel = new wxPanel(this);
    auto *content = new wxBoxSizer(wxVERTICAL);
    auto *columns = new wxBoxSizer(wxHORIZONTAL);
    add_pane(*panel, *columns, local, _("Local"));
    add_pane(*panel, *columns, remote, _("Remote"));
    content->Add(columns, 1, wxEXPAND);
    const auto gap = FromDIP(6);
    auto *bar = new wxBoxSizer(wxHORIZONTAL);
    upload = new wxButton(panel, wxID_ANY, _("Upload"));
    download = new wxButton(panel, wxID_ANY, _("Download"));
    refresh = new wxButton(panel, wxID_REFRESH);
    cancel = new wxButton(panel, wxID_CANCEL);
    for (auto *button : {upload, download, refresh, cancel}) bar->Add(button, 0, wxALL, gap);
    content->Add(bar, 0, wxALIGN_CENTER);
    progress = new wxGauge(panel, wxID_ANY, 1000);
    content->Add(progress, 0, wxEXPAND | wxALL, gap);
    panel->SetSizer(content);
    auto *menu = new wxMenu();
    auto command = [this, menu](wxButton *button, const wxString &label, auto callback) {
      auto *item = menu->Append(wxID_ANY, label);
      Bind(wxEVT_MENU, callback, item->GetId());
      if (button) button->Bind(wxEVT_BUTTON, callback);
    };
    command(nullptr, _("Local files\tCtrl+1"), [this](wxCommandEvent &) { local.list->SetFocus(); });
    command(nullptr, _("Remote files\tCtrl+2"), [this](wxCommandEvent &) { remote.list->SetFocus(); });
    command(upload, _("Upload\tCtrl+U"), [this](wxCommandEvent &) { start(Action::upload); });
    command(download, _("Download\tCtrl+D"), [this](wxCommandEvent &) { start(Action::download); });
    command(refresh, _("Refresh\tF5"), [this](wxCommandEvent &) { start(Action::refresh); });
    command(cancel, _("Cancel\tCtrl+K"), [this](wxCommandEvent &) {
      if (busy) (void)cancellation.cancel();
    });
    command(nullptr, _("Close\tCtrl+W"), [this](wxCommandEvent &) { Close(); });
    auto *menus = new wxMenuBar();
    menus->Append(menu, _("Transfer"));
    SetMenuBar(menus);
    CreateStatusBar();
    Bind(wxEVT_CLOSE_WINDOW, [this](wxCloseEvent &) {
      Hide();
      if (busy) (void)cancellation.cancel();
    });
    SetMinClientSize(FromDIP(wxSize(520, 280)));
    SetClientSize(FromDIP(wxSize(760, 440)));
  }

  void present() {
    if (stopping) return;
    const bool refresh_needed = !IsShown();
    Show();
    Raise();
    if (refresh_needed) start(Action::refresh);
  }

  cardio::promise<void> shutdown() {
    stopping = true;
    Hide();
    if (busy) (void)cancellation.cancel();
    if (operation) co_await *operation;
    operation.reset();
    client.reset();
    open = {};
    Destroy();
  }
};

void show_transfer_window(WxTransferWindow *&window, const std::string &service, OpenFileService open) {
  if (!window) window = new WxTransferWindow(service, std::move(open));
  window->present();
}

cardio::promise<void> stop_transfer_window(WxTransferWindow *&window) {
  return window ? std::exchange(window, nullptr)->shutdown() : cardio::resolved();
}

}
