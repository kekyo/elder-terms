// elder-terms: A terminal application, inspired by personal computing in the 1990s.
// Copyright (c) Kouji Matsui. (@kekyo@mi.kekyo.net)
// Under MIT.
// https://github.com/kekyo/elder-terms/

#include "modem-session.h"
#include "wx-modem-transfer.h"

namespace elder_terms {

static std::filesystem::path modem_path(const std::string &path) {
  return std::filesystem::path(std::u8string(path.begin(), path.end()));
}

cardio::promise<void> run_modem_session(TerminalTransferRequest request,
    TerminalTransferTransport stream, cardio::cancellation stop) {
  WxModemTransferRequest operation;
  operation.protocol = request.protocol;
  operation.direction = request.direction;
  operation.options = request.options;
  for (const auto &name : request.source_file_uris) operation.source_files.push_back(modem_path(name));
  if (request.direction == TerminalTransferDirection::receive) {
    operation.receive_path = modem_path(request.base_path);
    if (request.protocol == TerminalTransferProtocol::xmodem)
      operation.receive_path /= "received.bin";
  }
  std::uint64_t total = 0;
  operation.event = [&](const xyzm_async_transfer_event_t &event) {
    if (event.payload_delta && request.status) {
      total += event.payload_delta;
      request.status(std::to_string(total) + " bytes");
    }
  };
  co_await run_wx_modem_transfer_async(std::move(operation), std::move(stream), stop);
}

}
