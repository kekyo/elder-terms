// elder-terms: A terminal application, inspired by personal computing in the 1990s.
// Copyright (c) Kouji Matsui. (@kekyo@mi.kekyo.net)
// Under MIT.
// https://github.com/kekyo/elder-terms/

#pragma once

#include "file-transfer-job.h"
#include <functional>
#include <wx/frame.h>

class wxListCtrl;
class wxPanel;
class wxTextCtrl;
class wxButton;

namespace elder_terms {

/** The file window owns its execution slot and the associated transfer history. */
class WxTransferQueue {
  wxFrame &owner;
  std::shared_ptr<FileTransferQueue> queue;
  wxPanel *history = nullptr;
  wxListCtrl *rows = nullptr;
  wxTextCtrl *details = nullptr;
  wxButton *cancel_button = nullptr;
  wxButton *retry_button = nullptr;
  std::shared_ptr<RemoteFileClient> client;
  std::string service;
  std::function<void(const FileTransferRequest &)> retry_action;

  void update(const FileTransferJobSnapshot &job);
  void show_details();
  cardio::promise<FileTransferConflictAction> conflict(const FileTransferConflict &item, cardio::cancellation stop);
  cardio::promise<FileTransferFailureAction> failure(const FileTransferFailure &item, cardio::cancellation stop);

public:
  /** @param frame Window receiving decisions about this connection. */
  explicit WxTransferQueue(wxFrame &frame);
  /** @param connection Authenticated file service. @param name Protocol label. */
  void attach(std::shared_ptr<RemoteFileClient> connection, std::string name);
  /** @param closing Whether this is the final shutdown of the owner. */
  void disconnect(bool closing);
  /** @param request Immutable sources and destination captured when queued. */
  void add(const FileTransferRequest &request);
  /** Creates the history view embedded below the file panes. */
  wxPanel *create_history(wxWindow *parent);
  /** Registers the owner action used to submit a failed request again. */
  void set_retry_action(std::function<void(const FileTransferRequest &)> action);
  /** Focuses the embedded history. */
  void show();
  /**
   * Runs pending jobs one at a time, including jobs added during a transfer.
   * @param progress Reports current item, byte and item counts.
   * @param stop Cancels all requests when the file window closes.
   * @returns The final job snapshot, including skipped and failed item counts.
   */
  cardio::promise<FileTransferJobSnapshot> run(std::function<void(const FileTransferProgress &)> progress,
                                              cardio::cancellation stop);
};

}
