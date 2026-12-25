// elder-terms: A terminal application, inspired by personal computing in the 1990s.
// Copyright (c) Kouji Matsui. (@kekyo@mi.kekyo.net)
// Under MIT.
// https://github.com/kekyo/elder-terms/

#pragma once

#include "file-transfer-job.h"
#include <wx/frame.h>
#include <wx/weakref.h>

class wxListCtrl;

namespace elder_terms {

/** The file window owns its execution slot and the associated transfer history. */
class WxTransferQueue {
  wxFrame &owner;
  std::shared_ptr<FileTransferQueue> queue;
  wxWeakRef<wxFrame> history;
  wxListCtrl *rows = nullptr;
  std::shared_ptr<RemoteFileClient> client;
  std::string service;

  void update(const FileTransferJobSnapshot &job);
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
  /** Presents job details and a per-job cancellation action. */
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
