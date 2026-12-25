// elder-terms: A terminal application, inspired by personal computing in the 1990s.
// Copyright (c) Kouji Matsui. (@kekyo@mi.kekyo.net)
// Under MIT.
// https://github.com/kekyo/elder-terms/

#include "wx-transfer-queue.h"

#include <algorithm>
#include <ctime>
#include <wx/button.h>
#include <wx/listctrl.h>
#include <wx/msgdlg.h>
#include <wx/panel.h>
#include <wx/sizer.h>
#include <wx/stattext.h>
#include <wx/textctrl.h>

namespace elder_terms {

static wxString state_label(FileTransferJobState state) {
  switch (state) {
  case FileTransferJobState::queued: return _("Queued");
  case FileTransferJobState::discovering: return _("Reading files");
  case FileTransferJobState::transferring: return _("Transferring");
  case FileTransferJobState::awaiting_decision: return _("Waiting for a decision");
  case FileTransferJobState::cancelling: return _("Canceling");
  case FileTransferJobState::completed: return _("Completed");
  case FileTransferJobState::failed: return _("Failed");
  case FileTransferJobState::cancelled: return _("Canceled");
  }
  return {};
}

static wxString time_label(const std::optional<std::chrono::system_clock::time_point> &time) {
  if (!time) return {};
  const auto seconds = std::chrono::system_clock::to_time_t(*time);
  std::tm local{};
  char text[24];
  return localtime_r(&seconds, &local) &&
      std::strftime(text, sizeof(text), "%Y-%m-%d %H:%M:%S", &local)
      ? wxString::FromUTF8(text) : wxString();
}

WxTransferQueue::WxTransferQueue(wxFrame &frame)
    : owner(frame), queue(create_file_transfer_queue("wx", [this](const auto &job) { update(job); })) {}

void WxTransferQueue::attach(std::shared_ptr<RemoteFileClient> connection, std::string name) {
  service = std::move(name);
  client = std::move(connection);
  attach_file_transfer_queue(queue, client, service);
  show_details();
}

void WxTransferQueue::disconnect(bool closing) {
  disconnect_file_transfer_queue(queue, closing);
  client.reset();
  if (!closing) show_details();
}

void WxTransferQueue::add(const FileTransferRequest &request) {
  enqueue_file_transfer_job(queue, request);
}

void WxTransferQueue::set_retry_action(std::function<void(const FileTransferRequest &)> action) {
  retry_action = std::move(action);
}

void WxTransferQueue::update(const FileTransferJobSnapshot &job) {
  if (!history || history->IsBeingDeleted()) return;
  const auto &jobs = file_transfer_jobs(queue);
  const auto found = std::find_if(jobs.begin(), jobs.end(), [&job](const auto &item) {
    return file_transfer_job_snapshot(item).id == job.id;
  });
  if (found == jobs.end()) return;
  const auto index = static_cast<long>(found - jobs.begin());
  if (index >= rows->GetItemCount())
    rows->InsertItem(index, job.direction == FileTransferDirection::send ? _("Upload") : _("Download"));
  rows->SetItem(index, 1, state_label(job.state));
  const auto &progress = job.progress;
  const auto &path = progress.current_path.empty()
      ? (job.source_paths.empty() ? job.destination_directory : job.source_paths.front())
      : progress.current_path;
  rows->SetItem(index, 2, wxString::FromUTF8(file_transfer_job_path_label(job, path)));
  rows->SetItem(index, 3, wxString::FromUTF8(file_transfer_job_path_label(job, job.destination_directory)));
  rows->SetItem(index, 4, time_label(job.started_at));
  rows->SetItem(index, 5, time_label(job.finished_at));
  rows->SetItem(index, 6, wxString::FromUTF8(std::to_string(progress.transferred_bytes)));
  rows->SetItem(index, 7, wxString::FromUTF8(std::to_string(job.result ?
      job.result->succeeded_items : progress.completed_items)));
  rows->SetItem(index, 8, wxString::FromUTF8(std::to_string(job.result ?
      job.result->skipped_items : progress.skipped_items)));
  if (job.result) {
    rows->SetItem(index, 9, wxString::FromUTF8(std::to_string(job.result->failed_items)));
    rows->SetItem(index, 10, job.result->unprocessed_items
        ? wxString::FromUTF8(std::to_string(*job.result->unprocessed_items)) : _("Unknown"));
  }
  show_details();
}

void WxTransferQueue::show_details() {
  if (!rows || !details) return;
  const auto row = rows->GetNextItem(-1, wxLIST_NEXT_ALL, wxLIST_STATE_SELECTED);
  const auto &jobs = file_transfer_jobs(queue);
  if (row < 0 || static_cast<size_t>(row) >= jobs.size()) {
    details->ChangeValue({});
    cancel_button->Disable();
    retry_button->Disable();
    return;
  }
  const auto &job = file_transfer_job_snapshot(jobs.at(row));
  wxString text = wxString::FromUTF8(job.protocol) + "  " + state_label(job.state) + "\n";
  text += _("Destination") + ": " + wxString::FromUTF8(file_transfer_job_path_label(job, job.destination_directory)) + "\n";
  text += _("Started") + ": " + time_label(job.started_at) + "\n";
  text += _("Finished") + ": " + time_label(job.finished_at) + "\n";
  text += _("Sources") + ":\n";
  for (const auto &path : job.source_paths)
    text += "  " + wxString::FromUTF8(file_transfer_job_path_label(job, path)) + "\n";
  if (job.result) {
    for (const auto &failure : job.result->failures)
      text += wxString::FromUTF8(file_transfer_job_path_label(job, failure.source_path) + " → " +
          file_transfer_job_path_label(job, failure.destination_path) + ": " + failure.message) + "\n";
    for (const auto &path : job.result->temporary_paths)
      text += _("Temporary file") + ": " + wxString::FromUTF8(path) + "\n";
  }
  details->ChangeValue(text);
  cancel_button->Enable(!file_transfer_job_finished(job.state));
  retry_button->Enable(file_transfer_job_finished(job.state) && client && retry_action &&
      !job.source_paths.empty());
}

wxPanel *WxTransferQueue::create_history(wxWindow *parent) {
  history = new wxPanel(parent);
  history->SetName("transfer-history");
  auto *layout = new wxBoxSizer(wxVERTICAL);
  layout->Add(new wxStaticText(history, wxID_ANY, _("Transfers")), 0, wxALL, owner.FromDIP(4));
  rows = new wxListCtrl(history, wxID_ANY, wxDefaultPosition, wxDefaultSize, wxLC_REPORT | wxLC_SINGLE_SEL);
  rows->SetName("transfer-history-jobs");
  for (const auto &column : {_("Action"), _("Status"), _("File"), _("Destination"), _("Started"),
                             _("Finished"), _("Bytes"), _("Completed"), _("Skipped"), _("Failed"),
                             _("Unprocessed")})
    rows->AppendColumn(column, wxLIST_FORMAT_LEFT, owner.FromDIP(rows->GetColumnCount() == 2 ? 240 : 100));
  layout->Add(rows, 1, wxEXPAND);
  details = new wxTextCtrl(history, wxID_ANY, {}, wxDefaultPosition, wxDefaultSize,
      wxTE_READONLY | wxTE_MULTILINE);
  details->SetName("transfer-history-details");
  layout->Add(details, 0, wxEXPAND | wxTOP, owner.FromDIP(4));
  auto *buttons = new wxBoxSizer(wxHORIZONTAL);
  cancel_button = new wxButton(history, wxID_ANY, _("Cancel"));
  cancel_button->SetName("transfer-history-cancel");
  cancel_button->Bind(wxEVT_BUTTON, [this](wxCommandEvent &) {
    const auto row = rows->GetNextItem(-1, wxLIST_NEXT_ALL, wxLIST_STATE_SELECTED);
    if (row != -1) cancel_file_transfer_job(file_transfer_jobs(queue).at(row));
  });
  retry_button = new wxButton(history, wxID_ANY, _("Retry as new job"));
  retry_button->SetName("transfer-history-retry");
  retry_button->Bind(wxEVT_BUTTON, [this](wxCommandEvent &) {
    const auto row = rows->GetNextItem(-1, wxLIST_NEXT_ALL, wxLIST_STATE_SELECTED);
    const auto &jobs = file_transfer_jobs(queue);
    if (row < 0 || static_cast<size_t>(row) >= jobs.size() || !client || !retry_action) return;
    const auto &job = file_transfer_job_snapshot(jobs.at(row));
    if (!file_transfer_job_finished(job.state) || job.source_paths.empty()) return;
    FileTransferRequest request;
    request.direction = job.direction;
    request.source_paths = job.source_paths;
    request.destination_directory = job.destination_directory;
    request.receive_as_file = job.receive_as_file;
    retry_action(request);
  });
  auto *clear = new wxButton(history, wxID_ANY, _("Clear finished"));
  clear->Bind(wxEVT_BUTTON, [this](wxCommandEvent &) {
    clear_finished_file_transfer_jobs(queue);
    rows->DeleteAllItems();
    for (const auto &job : file_transfer_jobs(queue)) update(file_transfer_job_snapshot(job));
    show_details();
  });
  for (auto *button : {cancel_button, retry_button, clear})
    buttons->Add(button, 0, wxALL, owner.FromDIP(4));
  layout->Add(buttons, 0, wxALIGN_RIGHT);
  history->SetSizer(layout);
  rows->Bind(wxEVT_LIST_ITEM_SELECTED, [this](wxListEvent &) { show_details(); });
  rows->Bind(wxEVT_LIST_ITEM_DESELECTED, [this](wxListEvent &) { show_details(); });
  for (const auto &job : file_transfer_jobs(queue)) update(file_transfer_job_snapshot(job));
  show_details();
  return history;
}

void WxTransferQueue::show() {
  if (!history || history->IsBeingDeleted()) return;
  owner.Raise();
  auto selected = rows->GetNextItem(-1, wxLIST_NEXT_ALL, wxLIST_STATE_SELECTED);
  if (rows->GetItemCount() != 0 && selected == -1) {
    selected = rows->GetItemCount() - 1;
    rows->SetItemState(selected, wxLIST_STATE_SELECTED, wxLIST_STATE_SELECTED);
    show_details();
  }
  if (selected != -1) rows->EnsureVisible(selected);
  rows->SetFocus();
}

cardio::promise<FileTransferConflictAction> WxTransferQueue::conflict(
    const FileTransferConflict &item, cardio::cancellation stop) {
  stop.throw_if_cancellation_requested();
  const auto destination = item.direction == FileTransferDirection::send
      ? client->display_path(item.destination_path) : item.destination_path;
  wxMessageDialog dialog(&owner, wxString::FromUTF8(destination) + "\n" +
      _("The selected decision applies to all remaining conflicts."), _("Destination already exists"),
      wxYES_NO | wxNO_DEFAULT | wxCANCEL | wxICON_WARNING);
  dialog.SetYesNoCancelLabels(_("&Overwrite"), _("&Skip"), _("Cancel"));
  const int answer = dialog.ShowModal();
  stop.throw_if_cancellation_requested();
  co_return answer == wxID_YES ? FileTransferConflictAction::overwrite :
            answer == wxID_NO ? FileTransferConflictAction::skip : FileTransferConflictAction::cancel;
}

cardio::promise<FileTransferFailureAction> WxTransferQueue::failure(
    const FileTransferFailure &item, cardio::cancellation stop) {
  stop.throw_if_cancellation_requested();
  const auto source = item.direction == FileTransferDirection::receive
      ? client->display_path(item.source_path) : item.source_path;
  wxMessageDialog dialog(&owner, wxString::FromUTF8(source + "\n" + item.message), _("File transfer failed"),
                         wxYES_NO | wxCANCEL | wxCANCEL_DEFAULT | wxICON_ERROR);
  dialog.SetYesNoCancelLabels(_("&Retry"), _("&Skip"), _("Abort"));
  const int answer = dialog.ShowModal();
  stop.throw_if_cancellation_requested();
  co_return answer == wxID_YES ? FileTransferFailureAction::retry :
            answer == wxID_NO ? FileTransferFailureAction::skip : FileTransferFailureAction::abort;
}

cardio::promise<FileTransferJobSnapshot> WxTransferQueue::run(
    std::function<void(const FileTransferProgress &)> progress, cardio::cancellation stop) {
  FileTransferCallbacks callbacks;
  callbacks.conflict = [this](const auto &item, auto token) { return conflict(item, token); };
  callbacks.failure = [this](const auto &item, auto token) { return failure(item, token); };
  callbacks.progress = std::move(progress);
  auto task = run_file_transfer_queue_async(queue, std::move(callbacks), stop);
  co_await task;
  stop.throw_if_cancellation_requested();
  const auto &jobs = file_transfer_jobs(queue);
  if (jobs.empty()) throw std::runtime_error("Transfer queue is empty");
  co_return file_transfer_job_snapshot(jobs.back());
}

}
