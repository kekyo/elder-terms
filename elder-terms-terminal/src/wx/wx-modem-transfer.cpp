// elder-terms: A terminal application, inspired by personal computing in the 1990s.
// Copyright (c) Kouji Matsui. (@kekyo@mi.kekyo.net)
// Under MIT.
// https://github.com/kekyo/elder-terms/

#include "wx-modem-transfer.h"
#include "wx-modem-local.h"
#include "../terminal-transfer-send-buffer.h"

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cctype>
#include <exception>
#include <stdexcept>
#include <utility>
#include <glib.h>

namespace elder_terms {

static constexpr std::uint32_t handshake_timeout_ms = 5000;
static constexpr std::uint32_t block_timeout_ms = 5000;
static constexpr std::uint32_t retry_limit = 8;
static constexpr std::uint8_t pad_byte = 0x1a;
static std::atomic<std::uint64_t> transfer_serial{0};

static std::string utf8_filename(const std::filesystem::path &path) {
  const auto bytes = path.filename().u8string();
  return {reinterpret_cast<const char *>(bytes.data()), bytes.size()};
}

static std::filesystem::path file_from_utf8(const std::string &name) {
  const auto *first = reinterpret_cast<const char8_t *>(name.data());
  return std::filesystem::path(std::u8string(first, first + name.size()));
}

static bool safe_received_name(const std::string &name) {
  if (name.empty() || name == "." || name == ".." ||
      name.back() == '.' || name.back() == ' ' ||
      !g_utf8_validate(name.data(), name.size(), nullptr)) return false;
  for (const unsigned char letter : name)
    if (letter < 32 || letter == 127 || letter == '/' || letter == '\\' ||
        letter == ':' || letter == '<' || letter == '>' || letter == '"' ||
        letter == '|' || letter == '?' || letter == '*') return false;
  auto stem = name.substr(0, name.find('.'));
  std::transform(stem.begin(), stem.end(), stem.begin(), [](unsigned char letter) {
    return static_cast<char>(std::toupper(letter));
  });
  if (stem == "CON" || stem == "PRN" || stem == "AUX" || stem == "NUL") return false;
  if (stem.size() == 4 && (stem.substr(0, 3) == "COM" || stem.substr(0, 3) == "LPT") &&
      stem[3] >= '1' && stem[3] <= '9') return false;
  return true;
}

static std::filesystem::path temporary_path(const std::filesystem::path &target) {
  const auto tick = std::chrono::steady_clock::now().time_since_epoch().count();
  const auto serial = transfer_serial.fetch_add(1, std::memory_order_relaxed);
  return target.parent_path() / (target.filename().native() +
      std::filesystem::path(".elder-terms-part-" + std::to_string(tick) + "-" +
                            std::to_string(serial)).native());
}

struct SourceState {
  const std::vector<std::filesystem::path> *paths;
  std::size_t next = 0;
  std::unique_ptr<WxModemLocalFile> current;
};

struct SinkState {
  const WxModemTransferRequest *request;
  std::unique_ptr<WxModemLocalFile> current;
  std::filesystem::path temporary;
  std::filesystem::path target;
};

static xyzm_async_source_ops_t source_callbacks(SourceState &state) {
  xyzm_async_source_ops_t source;
  source.next = [&state](xyzm_async_file_info_t &info,
                         cardio::cancellation stop)
      -> cardio::promise<xyzm_async_status_t> {
    if (state.current) {
      co_await wx_modem_close(*state.current);
      state.current.reset();
    }
    stop.throw_if_cancellation_requested();
    if (state.next >= state.paths->size()) co_return xyzm_async_status_t::end;
    const auto path = (*state.paths)[state.next++];
    state.current = std::move(co_await wx_modem_open_source(path, stop));
    const auto name = utf8_filename(path);
    if (!safe_received_name(name)) throw xyzm_async_argument_error("Unsafe MODEM source name");
    info.name = name;
    info.size_bytes = state.current->size;
    co_return xyzm_async_status_t::ok;
  };
  source.read = [&state](std::span<std::uint8_t> buffer,
                         std::size_t &read_len, cardio::cancellation stop)
      -> cardio::promise<xyzm_async_status_t> {
    if (!state.current) throw xyzm_async_io_error("MODEM source is closed");
    auto bytes = std::span(reinterpret_cast<std::byte *>(buffer.data()), buffer.size());
    read_len = co_await wx_modem_read(*state.current, bytes, stop);
    co_return read_len ? xyzm_async_status_t::ok : xyzm_async_status_t::end;
  };
  source.seek = [&state](std::uint64_t offset, cardio::cancellation stop)
      -> cardio::promise<void> {
    if (!state.current) throw xyzm_async_io_error("MODEM source is closed");
    co_await wx_modem_seek(*state.current, offset, stop);
  };
  source.end = [&state](const xyzm_async_file_info_t &, std::exception_ptr,
                        cardio::cancellation) -> cardio::promise<void> {
    if (state.current) {
      co_await wx_modem_close(*state.current);
      state.current.reset();
    }
  };
  return source;
}

static xyzm_async_sink_ops_t sink_callbacks(SinkState &state) {
  xyzm_async_sink_ops_t sink;
  sink.begin = [&state](const xyzm_async_file_info_t &info,
                        std::uint64_t &resume_offset, cardio::cancellation stop)
      -> cardio::promise<void> {
    if (state.current) throw xyzm_async_io_error("MODEM destination is already open");
    if (state.request->protocol == TerminalTransferProtocol::xmodem) {
      state.target = state.request->receive_path;
    } else {
      const auto name = info.name.value_or("received.bin");
      if (!safe_received_name(name)) throw xyzm_async_argument_error("Unsafe MODEM receive name");
      state.target = state.request->receive_path / file_from_utf8(name);
    }
    if (co_await wx_modem_destination_exists(state.target, stop))
      throw xyzm_async_io_error("MODEM destination already exists");
    state.temporary = temporary_path(state.target);
    state.current = std::move(co_await wx_modem_create_destination(state.temporary, stop));
    resume_offset = 0;
  };
  sink.write = [&state](std::span<const std::uint8_t> buffer,
                        cardio::cancellation stop) -> cardio::promise<void> {
    if (!state.current) throw xyzm_async_io_error("MODEM destination is closed");
    const auto bytes = std::span(reinterpret_cast<const std::byte *>(buffer.data()), buffer.size());
    co_await wx_modem_write(*state.current, bytes, stop);
  };
  sink.end = [&state](const xyzm_async_file_info_t &, std::exception_ptr error,
                      cardio::cancellation stop) -> cardio::promise<void> {
    if (!state.current) co_return;
    auto file = std::move(state.current);
    co_await wx_modem_close(*file);
    file.reset();
    if (error) {
      // The part name belongs to this transfer only after exclusive creation.
      co_await wx_modem_remove(state.temporary);
      state.temporary.clear();
      co_return;
    }
    try {
      co_await wx_modem_commit(state.temporary, state.target, stop);
      state.temporary.clear();
    } catch (...) {
      // A failed move may have completed before its error was reported. Leave
      // the unique part name untouched when its ownership is uncertain.
      throw;
    }
  };
  return sink;
}

static xyzm_xmodem_send_opts_t xmodem_send_options(const TerminalTransferOptions &selected) {
  xyzm_xmodem_send_opts_t options{handshake_timeout_ms, block_timeout_ms, retry_limit,
                                  pad_byte, XYZM_XMODEM_CHECKSUM_MODE_AUTO,
                                  XYZM_XMODEM_PACKET_SIZE_1K};
  if (selected.xmodem_packet_size == TerminalTransferXmodemPacketSize::bytes_128)
    options.packet_size = XYZM_XMODEM_PACKET_SIZE_128;
  else if (selected.xmodem_packet_size != TerminalTransferXmodemPacketSize::bytes_1024)
    throw xyzm_async_argument_error("Unknown XMODEM packet size");
  if (selected.xmodem_checksum_mode == TerminalTransferXmodemChecksumMode::checksum)
    options.checksum_mode = XYZM_XMODEM_CHECKSUM_MODE_CHECKSUM;
  else if (selected.xmodem_checksum_mode == TerminalTransferXmodemChecksumMode::crc)
    options.checksum_mode = XYZM_XMODEM_CHECKSUM_MODE_CRC;
  else if (selected.xmodem_checksum_mode != TerminalTransferXmodemChecksumMode::automatic)
    throw xyzm_async_argument_error("Unknown XMODEM checksum mode");
  return options;
}

static xyzm_xmodem_receive_opts_t xmodem_receive_options(const TerminalTransferOptions &selected) {
  xyzm_xmodem_receive_opts_t options{handshake_timeout_ms, block_timeout_ms, retry_limit,
                                     pad_byte, XYZM_XMODEM_CHECKSUM_MODE_CRC};
  if (selected.xmodem_checksum_mode == TerminalTransferXmodemChecksumMode::checksum)
    options.checksum_mode = XYZM_XMODEM_CHECKSUM_MODE_CHECKSUM;
  else if (selected.xmodem_checksum_mode != TerminalTransferXmodemChecksumMode::automatic &&
           selected.xmodem_checksum_mode != TerminalTransferXmodemChecksumMode::crc)
    throw xyzm_async_argument_error("Unknown XMODEM checksum mode");
  return options;
}

static xyzm_ymodem_opts_t ymodem_options(const TerminalTransferOptions &selected, bool sending) {
  xyzm_ymodem_opts_t options{handshake_timeout_ms, block_timeout_ms, retry_limit,
                             pad_byte, XYZM_YMODEM_VARIANT_STANDARD};
  if (selected.ymodem_variant == TerminalTransferYmodemVariant::g)
    options.variant = XYZM_YMODEM_VARIANT_G;
  else if (selected.ymodem_variant == TerminalTransferYmodemVariant::automatic && sending)
    options.variant = XYZM_YMODEM_VARIANT_AUTO;
  else if (selected.ymodem_variant != TerminalTransferYmodemVariant::automatic &&
           selected.ymodem_variant != TerminalTransferYmodemVariant::standard)
    throw xyzm_async_argument_error("Unknown YMODEM variant");
  return options;
}

static xyzm_zmodem_opts_t zmodem_options() {
  return {handshake_timeout_ms, block_timeout_ms, retry_limit, pad_byte,
          0, 1, 1};
}

static cardio::promise<void> send_protocol(const WxModemTransferRequest &request,
    xyzm_async_link_ops_t &link, xyzm_async_transfer_observer_t &observer,
    xyzm_async_transfer_report_t &report, SourceState &state,
    cardio::cancellation stop) {
  auto source = source_callbacks(state);
  if (request.protocol == TerminalTransferProtocol::xmodem) {
    auto options = xmodem_send_options(request.options);
    xyzm_xmodem_send_async_request_t operation{&link, &source, &options, &observer};
    co_await xyzm_xmodem_send_async(&operation, &report, stop);
  } else if (request.protocol == TerminalTransferProtocol::ymodem) {
    auto options = ymodem_options(request.options, true);
    xyzm_ymodem_send_async_request_t operation{&link, &source, &options, &observer};
    co_await xyzm_ymodem_send_batch_async(&operation, &report, stop);
  } else if (request.protocol == TerminalTransferProtocol::zmodem) {
    auto options = zmodem_options();
    xyzm_zmodem_send_async_request_t operation{&link, &source, &options, &observer};
    co_await xyzm_zmodem_send_batch_async(&operation, &report, stop);
  } else throw xyzm_async_argument_error("Unknown MODEM protocol");
}

static cardio::promise<void> receive_protocol(const WxModemTransferRequest &request,
    xyzm_async_link_ops_t &link, xyzm_async_transfer_observer_t &observer,
    xyzm_async_transfer_report_t &report, SinkState &state,
    cardio::cancellation stop) {
  auto sink = sink_callbacks(state);
  if (request.protocol == TerminalTransferProtocol::xmodem) {
    auto options = xmodem_receive_options(request.options);
    xyzm_xmodem_receive_async_request_t operation{&link, &sink, &options, &observer};
    co_await xyzm_xmodem_receive_async(&operation, &report, stop);
  } else if (request.protocol == TerminalTransferProtocol::ymodem) {
    auto options = ymodem_options(request.options, false);
    xyzm_ymodem_receive_async_request_t operation{&link, &sink, &options, &observer};
    co_await xyzm_ymodem_receive_batch_async(&operation, &report, stop);
  } else if (request.protocol == TerminalTransferProtocol::zmodem) {
    auto options = zmodem_options();
    xyzm_zmodem_receive_async_request_t operation{&link, &sink, &options, &observer};
    co_await xyzm_zmodem_receive_batch_async(&operation, &report, stop);
  } else throw xyzm_async_argument_error("Unknown MODEM protocol");
}

cardio::promise<xyzm_async_transfer_report_t> run_wx_modem_transfer_async(
    WxModemTransferRequest request, TerminalTransferTransport transport,
    cardio::cancellation stop) {
  if (!transport.send || !transport.recv || !transport.now_ms)
    throw xyzm_async_argument_error("Missing MODEM transport callback");
  if (request.direction == TerminalTransferDirection::send) {
    if (request.source_files.empty() ||
        (request.protocol == TerminalTransferProtocol::xmodem && request.source_files.size() != 1))
      throw xyzm_async_argument_error("Invalid MODEM source file count");
  } else if (request.receive_path.empty()) {
    throw xyzm_async_argument_error("Missing MODEM receive path");
  }
  xyzm_async_transfer_report_t report{};
  xyzm_async_transfer_observer_t observer;
  observer.notify = [&request](const xyzm_async_transfer_event_t &event) {
    if (request.event) request.event(event);
  };
  std::unique_ptr<TerminalTransferSendBuffer> send_buffer;
  if (transport.buffer_ymodem_output && request.direction == TerminalTransferDirection::send &&
      request.protocol == TerminalTransferProtocol::ymodem)
    send_buffer = std::make_unique<TerminalTransferSendBuffer>();
  xyzm_async_link_ops_t link;
  link.now_ms = transport.now_ms;
  link.send = [&transport, &send_buffer](std::span<const std::uint8_t> bytes,
      std::uint32_t timeout, std::size_t &written, cardio::cancellation cancellation)
      -> cardio::promise<void> {
    if (send_buffer) co_await send_buffer->send_async(bytes, timeout, written,
        transport.send, transport.now_ms, cancellation);
    else co_await transport.send(bytes, timeout, written, cancellation);
  };
  link.recv = [&transport, &send_buffer](std::span<std::uint8_t> bytes,
      std::uint32_t timeout, std::size_t &read, cardio::cancellation cancellation)
      -> cardio::promise<void> {
    if (send_buffer && timeout)
      co_await send_buffer->flush_async(transport.send, transport.now_ms, cancellation);
    co_await transport.recv(bytes, timeout, read, cancellation);
  };
  std::exception_ptr failure;
  if (request.direction == TerminalTransferDirection::send) {
    SourceState state{.paths = &request.source_files, .next = 0, .current = {}};
    try {
      co_await send_protocol(request, link, observer, report, state, stop);
      if (send_buffer)
        co_await send_buffer->flush_async(transport.send, transport.now_ms, stop);
    } catch (...) { failure = std::current_exception(); }
    if (state.current) {
      try { co_await wx_modem_close(*state.current); }
      catch (...) { if (!failure) failure = std::current_exception(); }
    }
  } else {
    SinkState state{.request = &request, .current = {}, .temporary = {}, .target = {}};
    try { co_await receive_protocol(request, link, observer, report, state, stop); }
    catch (...) { failure = std::current_exception(); }
    if (state.current) {
      try {
        co_await wx_modem_close(*state.current);
        co_await wx_modem_remove(state.temporary);
      } catch (...) { if (!failure) failure = std::current_exception(); }
    }
  }
  if (transport.return_received) transport.return_received(report.unread_bytes);
  if (failure) std::rethrow_exception(failure);
  co_return report;
}

} // namespace elder_terms
