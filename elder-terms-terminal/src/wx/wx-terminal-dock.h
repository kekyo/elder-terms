// elder-terms: A terminal application, inspired by personal computing in the 1990s.
// Copyright (c) Kouji Matsui. (@kekyo@mi.kekyo.net)
// Under MIT.
#pragma once

#include "../terminal-dock-page.h"
#include "terminal-dispatcher.h"
#include <wx/app.h>
#include <wx/frame.h>

namespace elder_terms {

/** Borrowed resources for a live page while its host exists. */
struct WxDockSession {
  GtkWidget *attachment = nullptr; /**< Native drop area shared with file transfers. */
  TerminalRuntime *runtime = nullptr; /**< Terminal and connection. */
  TerminalLogState *log = nullptr; /**< Active log to flush or resume. */
  std::optional<TerminalTransportRequest> serial; /**< Recovery callbacks for a serial port. */
  std::function<void()> restore_links; /**< Reinstalls the host recognizer on rollback. */
  bool paused = false; /**< Avoid interpreting a handoff as a disconnect. */
};

/** Owns duplicated descriptors until an entire batch has committed. */
struct WxDockImport {
  DockPageImage image; /**< Snapshot with channel parameters. */
  int data = -1; /**< PTY, serial port or proxy. */
  int control = -1; /**< Optional proxy control socket. */
  TerminalCodecEndpoints codecs; /**< Active stateful converters. */

  WxDockImport() = default;
  WxDockImport(const WxDockImport &) = delete;
  WxDockImport &operator=(const WxDockImport &) = delete;
  ~WxDockImport() {
    if (data >= 0) close(data);
    if (control >= 0) close(control);
  }

  /**
   * Takes private copies before the descriptor list is released.
   * @param batch Received descriptor list and pages.
   * @param page Session being staged.
   * @return Whether all required descriptors are present.
   */
  bool stage(const DockBatch &batch, const DockPageImage &page) {
    image = page;
    auto get = [&](int index) {
      return index < 0 ? -1 : g_unix_fd_list_get(batch.descriptors.get(), index, nullptr);
    };
    data = get(page.descriptor);
    control = get(page.control_descriptor);
    codecs.decoder = adopt_terminal_codec_descriptor(get(page.decoder_descriptor));
    codecs.encoder = adopt_terminal_codec_descriptor(get(page.encoder_descriptor));
    return data >= 0 && (page.control_descriptor < 0 || control >= 0) &&
        (page.decoder_descriptor < 0 || codecs.decoder) && (page.encoder_descriptor < 0 || codecs.encoder);
  }

  /**
   * Restarts dispatch on the committed channel without starting a new shell.
   * @param session Prepared destination before its first map.
   * @return Whether the runtime took ownership of the descriptors.
   */
  bool resume(WxDockSession &session) {
    auto *connection = terminal_runtime_connection(session.runtime);
    const auto &page = image;
    terminal_log_resume_path(session.log, page.log);
    bool accepted = false;
    if (control >= 0)
      accepted = terminal_connection_resume_transport(connection, data, control, page.eof,
          page.encoding, page.capacity, page.chunk, codecs);
    else if (page.child)
      accepted = terminal_connection_resume_local(connection, data, page.eof, page.child,
          page.encoding, page.capacity, page.chunk, codecs);
    else if (session.serial) {
      auto &request = *session.serial;
      request.queue_capacity = page.capacity;
      request.io_chunk_size = page.chunk;
      accepted = terminal_runtime_resume_serial(session.runtime, {data, page.serial.carrier_observed},
          page.eof, request, codecs);
    }
    if (!accepted) return false;
    data = control = -1;
    terminal_runtime_restore_host_state(session.runtime, page.title, page.host_state.get());
    terminal_runtime_request_input_enabled(session.runtime, true);
    terminal_runtime_refresh(session.runtime);
    return true;
  }
};

/** Keeps the source process alive until a relay, child reaper or converter exits. */
struct WxDockLifetime {
  std::shared_ptr<TerminalDispatcher> loop = terminal_dispatcher(); /**< Owner of pending I/O. */
  wxFrame *anchor = new wxFrame(nullptr, wxID_ANY, ""); /**< Never mapped. */
  ~WxDockLifetime() {
    wxTheApp->CallAfter([frame = anchor, keep = loop] { frame->Destroy(); });
  }
};

}
