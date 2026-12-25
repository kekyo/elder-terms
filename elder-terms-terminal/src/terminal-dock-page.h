// elder-terms: A terminal application, inspired by personal computing in the 1990s.
// Copyright (c) Kouji Matsui. (@kekyo@mi.kekyo.net)
// Under MIT.
#pragma once

#include "terminal-dock-bus.h"
#include "terminal-log.h"
#include "terminal-runtime.h"
#include <unistd.h>

namespace elder_terms {

/**
 * Pauses a page and adds its live channel and decoder state to a dock offer.
 * @param batch Owner of the descriptors until the peer acknowledges the offer.
 * @param page Destination for the parser checkpoint, log and channel metadata.
 * @param runtime Source terminal, retained until commit or rollback.
 * @param log Source log, flushed before the peer can append to it.
 * @param profile Current connection including the active serial device.
 * @param retain Keeps an originating character converter alive after a move.
 * @returns Whether the complete page can be offered. The caller rolls back on failure.
 */
inline cardio::promise<bool> prepare_terminal_dock_page(DockBatch &batch, DockPageImage &page,
    TerminalRuntime *runtime, TerminalLogState *log, const TerminalConnectionProfile &profile,
    std::function<void(std::shared_ptr<cardio::promise<void>>)> retain) {
  auto *connection = terminal_runtime_connection(runtime);
  if (!terminal_runtime_pause_input_for_handoff(runtime)) co_return false;
  auto keep_fd = [&](int fd) {
    const int index = g_unix_fd_list_append(batch.descriptors.get(), fd, nullptr);
    close(fd);
    return index;
  };
  TerminalCodecHandoff codecs;
  if (profile.kind != TerminalConnectionKind::local_shell) {
    auto image = co_await terminal_connection_prepare_transport_handoff(connection);
    if (!image) co_return false;
    page.descriptor = keep_fd(image->data_fd);
    if (image->control_fd >= 0) {
      page.control_descriptor = keep_fd(image->control_fd);
      if (page.control_descriptor < 0) co_return false;
    } else {
      const auto &serial = std::get<SerialConnectionSettings>(profile.settings);
      page.serial = {serial.device, serial_device_match_mode_to_string(serial.device_match_mode),
          serial.device_usb_serial.value_or(""), image->serial_carrier_observed};
    }
    page.encoding = std::move(image->encoding);
    codecs = std::move(image->codecs);
    page.checkpoint = std::move(image->checkpoint);
    page.eof = image->input_finished;
    page.capacity = image->queue_capacity;
    page.chunk = image->io_chunk_size;
  } else {
    auto image = co_await terminal_connection_prepare_local_handoff(connection);
    if (!image) co_return false;
    page.descriptor = keep_fd(image->master_fd);
    page.encoding = std::move(image->encoding);
    codecs = std::move(image->codecs);
    page.checkpoint = std::move(image->checkpoint);
    page.eof = image->input_finished;
    page.capacity = image->queue_capacity;
    page.chunk = image->io_chunk_size;
    page.child = image->child;
  }
  for (auto &job : codecs.origins) retain(std::move(job));
  const auto keep_codec = [&](const auto &endpoint) {
    return endpoint ? g_unix_fd_list_append(batch.descriptors.get(),
        terminal_codec_descriptor(endpoint), nullptr) : -1;
  };
  page.decoder_descriptor = keep_codec(codecs.endpoints.decoder);
  page.encoder_descriptor = keep_codec(codecs.endpoints.encoder);
  if (page.descriptor < 0 || (codecs.endpoints.decoder && page.decoder_descriptor < 0) ||
      (codecs.endpoints.encoder && page.encoder_descriptor < 0)) co_return false;
  page.host_state = terminal_runtime_save_host_state(runtime);
  if (!page.host_state) co_return false;
  page.log = co_await terminal_log_handoff_path(log);
  co_return true;
}

}
