// elder-terms: A terminal application, inspired by personal computing in the 1990s.
// Copyright (c) Kouji Matsui. (@kekyo@mi.kekyo.net)
// Under MIT.
// https://github.com/kekyo/elder-terms/

#pragma once

#include "../terminal-transfer-runner.h"

#include <filesystem>
#include <functional>
#include <vector>

namespace elder_terms {

/** One X/Y/ZMODEM operation over an exclusively borrowed terminal stream. */
struct WxModemTransferRequest {
  /** Protocol selected for this operation. */
  TerminalTransferProtocol protocol = TerminalTransferProtocol::zmodem;
  /** Whether local files are sent or received. */
  TerminalTransferDirection direction = TerminalTransferDirection::send;
  /** Protocol options selected by the user. */
  TerminalTransferOptions options;
  /** Complete local source paths; one for XMODEM, one or more for Y/ZMODEM. */
  std::vector<std::filesystem::path> source_files;
  /** Complete output file for XMODEM, or output directory for Y/ZMODEM. */
  std::filesystem::path receive_path;
  /** Synchronous protocol event, called on the current Cardio dispatcher. */
  std::function<void(const xyzm_async_transfer_event_t &)> event;
};

/**
 * Runs a transfer while the caller owns the terminal byte stream exclusively.
 * @param request Local paths, direction, protocol and optional progress events.
 * @param transport Eight-bit-clean raw send and receive callbacks. The caller
 * must retain their resources and return unread bytes to terminal display.
 * @param stop Cancels protocol and local file operations.
 * @returns Final protocol report after a successful transfer.
 * @remarks Received files are created without overwriting existing names.
 * File I/O and transport callbacks use the active Cardio dispatcher group.
 */
cardio::promise<xyzm_async_transfer_report_t> run_wx_modem_transfer_async(
    WxModemTransferRequest request, TerminalTransferTransport transport,
    cardio::cancellation stop);

} // namespace elder_terms
