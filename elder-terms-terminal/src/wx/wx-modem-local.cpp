// elder-terms: A terminal application, inspired by personal computing in the 1990s.
// Copyright (c) Kouji Matsui. (@kekyo@mi.kekyo.net)
// Under MIT.
// https://github.com/kekyo/elder-terms/

#include "wx-modem-local.h"

#include <algorithm>
#include <limits>
#include <stdexcept>
#include <utility>

namespace elder_terms {

WxModemLocalFile::~WxModemLocalFile() {
#ifdef _WIN32
  if (handle != INVALID_HANDLE_VALUE) CloseHandle(handle);
#else
  if (input) g_object_unref(input);
  if (output) g_object_unref(output);
  if (file) g_object_unref(file);
#endif
}

#ifdef _WIN32
static std::runtime_error file_error(const char *operation) {
  return std::runtime_error(std::string(operation) + " failed (Win32 " +
                            std::to_string(GetLastError()) + ")");
}

cardio::promise<std::unique_ptr<WxModemLocalFile>> wx_modem_open_source(
    std::filesystem::path path, cardio::cancellation stop) {
  stop.throw_if_cancellation_requested();
  auto file = std::make_unique<WxModemLocalFile>();
  file->handle = CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ,
                             nullptr, OPEN_EXISTING, FILE_FLAG_OVERLAPPED |
                             FILE_FLAG_OPEN_REPARSE_POINT, nullptr);
  if (file->handle == INVALID_HANDLE_VALUE) throw file_error("Open MODEM source");
  BY_HANDLE_FILE_INFORMATION attributes{};
  LARGE_INTEGER length{};
  if (!GetFileInformationByHandle(file->handle, &attributes) ||
      !GetFileSizeEx(file->handle, &length))
    throw file_error("Inspect MODEM source");
  if ((attributes.dwFileAttributes & (FILE_ATTRIBUTE_DIRECTORY | FILE_ATTRIBUTE_REPARSE_POINT)) != 0 ||
      length.QuadPart < 0)
    throw std::runtime_error("MODEM source must be a regular file");
  file->size = static_cast<std::uint64_t>(length.QuadPart);
  co_return file;
}

cardio::promise<std::unique_ptr<WxModemLocalFile>> wx_modem_create_destination(
    std::filesystem::path path, cardio::cancellation stop) {
  stop.throw_if_cancellation_requested();
  auto file = std::make_unique<WxModemLocalFile>();
  file->handle = CreateFileW(path.c_str(), GENERIC_WRITE, 0, nullptr,
                             CREATE_NEW, FILE_ATTRIBUTE_NORMAL | FILE_FLAG_OVERLAPPED,
                             nullptr);
  if (file->handle == INVALID_HANDLE_VALUE) throw file_error("Create MODEM destination");
  co_return file;
}

cardio::promise<bool> wx_modem_destination_exists(
    std::filesystem::path path, cardio::cancellation stop) {
  stop.throw_if_cancellation_requested();
  if (GetFileAttributesW(path.c_str()) != INVALID_FILE_ATTRIBUTES) co_return true;
  if (GetLastError() == ERROR_FILE_NOT_FOUND) co_return false;
  throw file_error("Inspect MODEM destination");
}

cardio::promise<std::size_t> wx_modem_read(WxModemLocalFile &file,
    std::span<std::byte> buffer, cardio::cancellation stop) {
  stop.throw_if_cancellation_requested();
  if (file.offset >= file.size) co_return 0;
  LARGE_INTEGER length{};
  if (!GetFileSizeEx(file.handle, &length) || length.QuadPart < 0)
    throw file_error("Inspect MODEM source size");
  if (file.offset >= static_cast<std::uint64_t>(length.QuadPart))
    throw std::runtime_error("MODEM source shrank during transfer");
  const auto remaining = static_cast<std::size_t>(std::min<std::uint64_t>(
      file.size - file.offset, buffer.size()));
  const auto count = co_await cardio::win32::read(file.handle,
      buffer.first(remaining), file.offset, stop);
  if (!count) throw std::runtime_error("MODEM source ended early");
  file.offset += count;
  co_return count;
}

cardio::promise<void> wx_modem_write(WxModemLocalFile &file,
    std::span<const std::byte> buffer, cardio::cancellation stop) {
  std::size_t written = 0;
  while (written < buffer.size()) {
    const auto count = co_await cardio::win32::write(file.handle,
        buffer.subspan(written), file.offset, stop);
    if (!count) throw std::runtime_error("MODEM destination write was incomplete");
    file.offset += count;
    written += count;
  }
}

cardio::promise<void> wx_modem_seek(WxModemLocalFile &file,
    std::uint64_t offset, cardio::cancellation stop) {
  stop.throw_if_cancellation_requested();
  if (offset > file.size) throw std::runtime_error("MODEM seek exceeds source size");
  file.offset = offset;
  co_return;
}

cardio::promise<void> wx_modem_close(WxModemLocalFile &file) {
  if (file.handle != INVALID_HANDLE_VALUE) {
    const auto handle = std::exchange(file.handle, INVALID_HANDLE_VALUE);
    if (!CloseHandle(handle)) throw file_error("Close MODEM file");
  }
  co_return;
}

cardio::promise<void> wx_modem_remove(std::filesystem::path path) {
  if (!DeleteFileW(path.c_str())) throw file_error("Remove MODEM temporary file");
  co_return;
}

cardio::promise<void> wx_modem_commit(std::filesystem::path temporary,
    std::filesystem::path destination, cardio::cancellation stop) {
  stop.throw_if_cancellation_requested();
  if (!MoveFileW(temporary.c_str(), destination.c_str()))
    throw file_error("Commit MODEM file");
  co_return;
}
#else
using FileInfo = std::unique_ptr<GFileInfo, decltype(&g_object_unref)>;

static cardio::promise<FileInfo> inspect_source(GFile *file,
    cardio::cancellation stop) {
  co_return FileInfo(co_await cardio::gio::submit<GFileInfo *>(
      [file](GCancellable *cancel, GAsyncReadyCallback callback, gpointer user) {
        g_file_query_info_async(file, G_FILE_ATTRIBUTE_STANDARD_TYPE ","
            G_FILE_ATTRIBUTE_STANDARD_SIZE, G_FILE_QUERY_INFO_NOFOLLOW_SYMLINKS,
            G_PRIORITY_DEFAULT, cancel, callback, user);
      }, [](GObject *object, GAsyncResult *result, GError **error) {
        return g_file_query_info_finish(G_FILE(object), result, error);
      }, stop), &g_object_unref);
}

cardio::promise<std::unique_ptr<WxModemLocalFile>> wx_modem_open_source(
    std::filesystem::path path, cardio::cancellation stop) {
  auto file = std::make_unique<WxModemLocalFile>();
  file->file = g_file_new_for_path(path.c_str());
  const auto info = std::move(co_await inspect_source(file->file, stop));
  if (g_file_info_get_file_type(info.get()) != G_FILE_TYPE_REGULAR)
    throw std::runtime_error("MODEM source must be a regular file");
  const auto length = g_file_info_get_size(info.get());
  if (length < 0) throw std::runtime_error("Invalid MODEM source size");
  file->size = static_cast<std::uint64_t>(length);
  file->input = G_INPUT_STREAM(co_await cardio::gio::submit<GFileInputStream *>(
      [source = file->file](GCancellable *cancel, GAsyncReadyCallback callback, gpointer user) {
        g_file_read_async(source, G_PRIORITY_DEFAULT, cancel, callback, user);
      }, [](GObject *object, GAsyncResult *result, GError **error) {
        return g_file_read_finish(G_FILE(object), result, error);
      }, stop));
  co_return file;
}

cardio::promise<std::unique_ptr<WxModemLocalFile>> wx_modem_create_destination(
    std::filesystem::path path, cardio::cancellation stop) {
  auto file = std::make_unique<WxModemLocalFile>();
  file->file = g_file_new_for_path(path.c_str());
  file->output = G_OUTPUT_STREAM(co_await cardio::gio::submit<GFileOutputStream *>(
      [target = file->file](GCancellable *cancel, GAsyncReadyCallback callback, gpointer user) {
        g_file_create_async(target, G_FILE_CREATE_PRIVATE, G_PRIORITY_DEFAULT,
                            cancel, callback, user);
      }, [](GObject *object, GAsyncResult *result, GError **error) {
        return g_file_create_finish(G_FILE(object), result, error);
      }, stop));
  co_return file;
}

cardio::promise<bool> wx_modem_destination_exists(
    std::filesystem::path path, cardio::cancellation stop) {
  std::unique_ptr<GFile, decltype(&g_object_unref)> file(g_file_new_for_path(path.c_str()), &g_object_unref);
  try {
    co_await inspect_source(file.get(), stop);
  } catch (const cardio::gio::gio_error &error) {
    if (error.domain() == G_IO_ERROR && error.code() == G_IO_ERROR_NOT_FOUND) co_return false;
    throw;
  }
  co_return true;
}

cardio::promise<std::size_t> wx_modem_read(WxModemLocalFile &file,
    std::span<std::byte> buffer, cardio::cancellation stop) {
  if (file.offset >= file.size) co_return 0;
  const auto remaining = static_cast<std::size_t>(std::min<std::uint64_t>(
      file.size - file.offset, buffer.size()));
  const auto count = co_await cardio::gio::read(file.input, buffer.first(remaining), stop);
  if (!count) throw std::runtime_error("MODEM source ended early");
  file.offset += count;
  co_return count;
}

cardio::promise<void> wx_modem_write(WxModemLocalFile &file,
    std::span<const std::byte> buffer, cardio::cancellation stop) {
  std::size_t written = 0;
  while (written < buffer.size()) {
    const auto count = co_await cardio::gio::write(file.output,
        buffer.subspan(written), stop);
    if (!count) throw std::runtime_error("MODEM destination write was incomplete");
    file.offset += count;
    written += count;
  }
}

cardio::promise<void> wx_modem_seek(WxModemLocalFile &file,
    std::uint64_t offset, cardio::cancellation stop) {
  stop.throw_if_cancellation_requested();
  if (offset > file.size || offset > static_cast<std::uint64_t>(std::numeric_limits<goffset>::max()) ||
      !G_IS_SEEKABLE(file.input))
    throw std::runtime_error("MODEM source cannot seek");
  GError *error = nullptr;
  if (!g_seekable_seek(G_SEEKABLE(file.input), static_cast<goffset>(offset),
                       G_SEEK_SET, nullptr, &error)) {
    const std::string message = error && error->message ? error->message : "MODEM seek failed";
    g_clear_error(&error);
    throw std::runtime_error(message);
  }
  file.offset = offset;
  co_return;
}

cardio::promise<void> wx_modem_close(WxModemLocalFile &file) {
  if (file.input)
    co_await cardio::gio::close(file.input, G_PRIORITY_DEFAULT);
  if (file.output)
    co_await cardio::gio::close(file.output, G_PRIORITY_DEFAULT);
}

cardio::promise<void> wx_modem_remove(std::filesystem::path path) {
  std::unique_ptr<GFile, decltype(&g_object_unref)> file(g_file_new_for_path(path.c_str()), &g_object_unref);
  co_await cardio::gio::submit<void>(
      [target = file.get()](GCancellable *cancel, GAsyncReadyCallback callback, gpointer user) {
        g_file_delete_async(target, G_PRIORITY_DEFAULT, cancel, callback, user);
      }, [](GObject *object, GAsyncResult *result, GError **error) {
        if (!g_file_delete_finish(G_FILE(object), result, error))
          throw cardio::gio::gio_error(*error);
      }, {});
}

cardio::promise<void> wx_modem_commit(std::filesystem::path temporary,
    std::filesystem::path destination, cardio::cancellation stop) {
  std::unique_ptr<GFile, decltype(&g_object_unref)> source(g_file_new_for_path(temporary.c_str()), &g_object_unref);
  std::unique_ptr<GFile, decltype(&g_object_unref)> target(g_file_new_for_path(destination.c_str()), &g_object_unref);
  co_await cardio::gio::submit<void>(
      [source = source.get(), target = target.get()](GCancellable *cancel,
          GAsyncReadyCallback callback, gpointer user) {
        g_file_move_async(source, target,
            static_cast<GFileCopyFlags>(G_FILE_COPY_NOFOLLOW_SYMLINKS |
                                        G_FILE_COPY_NO_FALLBACK_FOR_MOVE),
            G_PRIORITY_DEFAULT, cancel, nullptr, nullptr, callback, user);
      }, [](GObject *object, GAsyncResult *result, GError **error) {
        if (!g_file_move_finish(G_FILE(object), result, error))
          throw cardio::gio::gio_error(*error);
      }, stop);
}
#endif

} // namespace elder_terms
