// elder-terms: A terminal application, inspired by personal computing in the 1990s.
// Copyright (c) Kouji Matsui. (@kekyo@mi.kekyo.net)
// Under MIT.
// https://github.com/kekyo/elder-terms/

#pragma once

#include <cardio.h>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <memory>
#include <span>

#ifdef _WIN32
#include <windows.h>
#else
#include <gio/gio.h>
#endif

namespace elder_terms {

/** Internal file state for one asynchronous MODEM source or destination. */
struct WxModemLocalFile {
#ifdef _WIN32
  HANDLE handle = INVALID_HANDLE_VALUE;
#else
  GFile *file = nullptr;
  GInputStream *input = nullptr;
  GOutputStream *output = nullptr;
#endif
  std::uint64_t offset = 0;
  std::uint64_t size = 0;
  ~WxModemLocalFile();
};

cardio::promise<std::unique_ptr<WxModemLocalFile>> wx_modem_open_source(
    std::filesystem::path path, cardio::cancellation stop);
cardio::promise<std::unique_ptr<WxModemLocalFile>> wx_modem_create_destination(
    std::filesystem::path path, cardio::cancellation stop);
cardio::promise<bool> wx_modem_destination_exists(
    std::filesystem::path path, cardio::cancellation stop);
cardio::promise<std::size_t> wx_modem_read(WxModemLocalFile &file,
    std::span<std::byte> buffer, cardio::cancellation stop);
cardio::promise<void> wx_modem_write(WxModemLocalFile &file,
    std::span<const std::byte> buffer, cardio::cancellation stop);
cardio::promise<void> wx_modem_seek(WxModemLocalFile &file,
    std::uint64_t offset, cardio::cancellation stop);
cardio::promise<void> wx_modem_close(WxModemLocalFile &file);
cardio::promise<void> wx_modem_remove(std::filesystem::path path);
cardio::promise<void> wx_modem_commit(std::filesystem::path temporary,
    std::filesystem::path destination, cardio::cancellation stop);

} // namespace elder_terms
