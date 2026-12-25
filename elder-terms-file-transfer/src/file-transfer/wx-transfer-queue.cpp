// elder-terms: A terminal application, inspired by personal computing in the 1990s.
// Copyright (c) Kouji Matsui. (@kekyo@mi.kekyo.net)
// Under MIT.
// https://github.com/kekyo/elder-terms/

#include "wx-transfer-queue.h"

#include <algorithm>
#include <wx/button.h>
#include <wx/listctrl.h>
#include <wx/msgdlg.h>
#include <wx/panel.h>
#include <wx/sizer.h>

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

WxTransferQueue::WxTransferQueue(wxFrame &frame)
    : owner(frame), queue(create_file_transfer_queue("wx", [this](const auto &job) { update(job); })) {}

void WxTransferQueue::attach(std::shared_ptr<RemoteFileClient> connection, std::string name) {
  service = std::move(name);
  client = std::move(connection);
  attach_file_transfer_queue(queue, client, service);
  if (history) history->SetTitle(_("Transfers") + " - " + wxString::FromUTF8(service));
}

void WxTransferQueue::disconnect(bool closing) {
  disconnect_file_transfer_queue(queue, closing);
  client.reset();
  if (history && closing) history->Destroy();
}

void WxTransferQueue::add(const FileTransferRequest &request) {
  enqueue_file_transfer_job(queue, request);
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
  const auto &path = progress.current_path.empty() ? job.source_paths.front() : progress.current_path;
  rows->SetItem(index, 2, wxString::FromUTF8(file_transfer_job_path_label(job, path)));
  rows->SetItem(index, 3, wxString::FromUTF8(std::to_string(progress.transferred_bytes)));
  rows->SetItem(index, 4, wxString::FromUTF8(std::to_string(job.result ?
      job.result->succeeded_items : progress.completed_items)));
  rows->SetItem(index, 5, wxString::FromUTF8(std::to_string(job.result ?
      job.result->skipped_items : progress.skipped_items)));
  if (job.result) {
    rows->SetItem(index, 6, wxString::FromUTF8(std::to_string(job.result->failed_items)));
    if (!job.result->failures.empty())
      rows->SetItem(index, 7, wxString::FromUTF8(job.result->failures.front().message));
  }
}

void WxTransferQueue::show() {
  if (history && !history->IsBeingDeleted()) {
    history->Raise();
    return;
  }
  auto *frame = new wxFrame(&owner, wxID_ANY, _("Transfers") + " - " + wxString::FromUTF8(service));
  history = frame;
  auto *panel = new wxPanel(frame);
  auto *layout = new wxBoxSizer(wxVERTICAL);
  rows = new wxListCtrl(panel, wxID_ANY, wxDefaultPosition, wxDefaultSize, wxLC_REPORT | wxLC_SINGLE_SEL);
  for (const auto &column : {_("Action"), _("Status"), _("File"), _("Bytes"), _("Completed"),
                             _("Skipped"), _("Failed"), _("Error")})
    rows->AppendColumn(column, wxLIST_FORMAT_LEFT, frame->FromDIP(rows->GetColumnCount() == 2 ? 260 : 100));
  for (const auto &job : file_transfer_jobs(queue)) update(file_transfer_job_snapshot(job));
  layout->Add(rows, 1, wxEXPAND);
  auto *buttons = new wxBoxSizer(wxHORIZONTAL);
  auto *cancel = new wxButton(panel, wxID_CANCEL);
  cancel->Bind(wxEVT_BUTTON, [this](wxCommandEvent &) {
    const auto row = rows->GetNextItem(-1, wxLIST_NEXT_ALL, wxLIST_STATE_SELECTED);
    if (row != -1) cancel_file_transfer_job(file_transfer_jobs(queue).at(row));
  });
  auto *clear = new wxButton(panel, wxID_ANY, _("Clear finished"));
  clear->Bind(wxEVT_BUTTON, [this](wxCommandEvent &) {
    clear_finished_file_transfer_jobs(queue);
    rows->DeleteAllItems();
    for (const auto &job : file_transfer_jobs(queue)) update(file_transfer_job_snapshot(job));
  });
  for (auto *button : {cancel, clear}) buttons->Add(button, 0, wxALL, frame->FromDIP(5));
  layout->Add(buttons, 0, wxALIGN_CENTER);
  panel->SetSizer(layout);
  frame->Bind(wxEVT_CHAR_HOOK, [frame](wxKeyEvent &event) {
    if (event.GetKeyCode() == WXK_ESCAPE) frame->Close();
    else event.Skip();
  });
  frame->SetClientSize(frame->FromDIP(wxSize(960, 340)));
  frame->Show();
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
