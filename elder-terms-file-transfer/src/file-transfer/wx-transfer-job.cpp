// elder-terms: A terminal application, inspired by personal computing in the 1990s.
// Copyright (c) Kouji Matsui. (@kekyo@mi.kekyo.net)
// Under MIT.
// https://github.com/kekyo/elder-terms/

#ifndef _WIN32
#include <gio/gio.h>
#endif
#include "wx-transfer-job.h"

#include <array>
#include <atomic>
#include <chrono>
#include <exception>
#include <limits>
#include <stdexcept>
#include <utility>

#ifdef _WIN32
#include <windows.h>
#endif

namespace elder_terms {

static constexpr std::size_t wx_transfer_chunk_size = 64 * 1024;
static std::atomic<std::uint64_t> wx_transfer_serial{0};

static std::string transfer_suffix() {
  const auto tick = std::chrono::steady_clock::now().time_since_epoch().count();
  const auto number = wx_transfer_serial.fetch_add(1, std::memory_order_relaxed);
  return ".elder-terms-part-" + std::to_string(tick) + "-" + std::to_string(number);
}

static std::string failure_text(std::exception_ptr failure) {
  try { std::rethrow_exception(failure); }
  catch (const std::exception &error) { return error.what(); }
  catch (...) { return "Unknown transfer failure"; }
}

struct LocalStream {
#ifdef _WIN32
  HANDLE handle = INVALID_HANDLE_VALUE;
  std::uint64_t offset = 0;
  ~LocalStream() {
    if (handle != INVALID_HANDLE_VALUE) CloseHandle(handle);
  }
#else
  GFile *file = nullptr;
  GInputStream *input = nullptr;
  GOutputStream *output = nullptr;
  ~LocalStream() {
    if (input) g_object_unref(input);
    if (output) g_object_unref(output);
    if (file) g_object_unref(file);
  }
#endif
  std::uint64_t size = 0;
};

#ifdef _WIN32
static std::runtime_error win_error(const char *operation) {
  return std::runtime_error(std::string(operation) + " failed (Win32 " +
                            std::to_string(GetLastError()) + ")");
}

static cardio::promise<void> require_new_destination(
    const std::filesystem::path &path, cardio::cancellation stop) {
  stop.throw_if_cancellation_requested();
  if (GetFileAttributesW(path.c_str()) != INVALID_FILE_ATTRIBUTES)
    throw std::runtime_error("Local destination already exists");
  if (GetLastError() != ERROR_FILE_NOT_FOUND) throw win_error("Inspect local destination");
  co_return;
}

static cardio::promise<std::unique_ptr<LocalStream>> open_local_source(
    const std::filesystem::path &path, cardio::cancellation stop) {
  stop.throw_if_cancellation_requested();
  auto stream = std::make_unique<LocalStream>();
  stream->handle = CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ,
                               nullptr, OPEN_EXISTING,
                               FILE_ATTRIBUTE_NORMAL | FILE_FLAG_OVERLAPPED, nullptr);
  if (stream->handle == INVALID_HANDLE_VALUE) throw win_error("Open local source");
  LARGE_INTEGER length{};
  if (!GetFileSizeEx(stream->handle, &length) || length.QuadPart < 0)
    throw win_error("Query local source size");
  stream->size = static_cast<std::uint64_t>(length.QuadPart);
  co_return stream;
}

static cardio::promise<std::unique_ptr<LocalStream>> create_local_temporary(
    const std::filesystem::path &path, cardio::cancellation stop) {
  stop.throw_if_cancellation_requested();
  auto stream = std::make_unique<LocalStream>();
  stream->handle = CreateFileW(path.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_NEW,
                               FILE_ATTRIBUTE_NORMAL | FILE_FLAG_OVERLAPPED, nullptr);
  if (stream->handle == INVALID_HANDLE_VALUE) throw win_error("Create local temporary file");
  co_return stream;
}

static cardio::promise<std::size_t> read_local(LocalStream &stream,
    std::span<std::byte> buffer, cardio::cancellation stop) {
  stop.throw_if_cancellation_requested();
  LARGE_INTEGER length{};
  if (!GetFileSizeEx(stream.handle, &length) || length.QuadPart < 0)
    throw win_error("Query local source size");
  if (stream.offset >= static_cast<std::uint64_t>(length.QuadPart)) co_return 0;
  const auto count = co_await cardio::win32::read(stream.handle, buffer, stream.offset, stop);
  stream.offset += count;
  co_return count;
}

static cardio::promise<void> write_local(LocalStream &stream,
    std::span<const std::byte> buffer, cardio::cancellation stop) {
  std::size_t written = 0;
  while (written < buffer.size()) {
    const auto count = co_await cardio::win32::write(
        stream.handle, buffer.subspan(written), stream.offset, stop);
    if (count == 0) throw std::runtime_error("Short local write");
    written += count;
    stream.offset += count;
  }
}

static cardio::promise<void> close_local(LocalStream &stream, cardio::cancellation) {
  if (stream.handle != INVALID_HANDLE_VALUE) {
    const auto handle = std::exchange(stream.handle, INVALID_HANDLE_VALUE);
    if (!CloseHandle(handle)) throw win_error("Close local file");
  }
  co_return;
}

static cardio::promise<void> remove_local(const std::filesystem::path &path) {
  if (!DeleteFileW(path.c_str())) throw win_error("Remove local temporary file");
  co_return;
}

static cardio::promise<void> commit_local(const std::filesystem::path &temporary,
                                          const std::filesystem::path &destination,
                                          cardio::cancellation stop) {
  stop.throw_if_cancellation_requested();
  if (!MoveFileW(temporary.c_str(), destination.c_str()))
    throw win_error("Commit local file");
  co_return;
}
#else
using LocalInfo = std::unique_ptr<GFileInfo, decltype(&g_object_unref)>;

static cardio::promise<LocalInfo> inspect_local(GFile *file, cardio::cancellation stop) {
  co_return LocalInfo(co_await cardio::gio::submit<GFileInfo *>(
          [file](GCancellable *cancel, GAsyncReadyCallback callback, gpointer user) {
            g_file_query_info_async(file, G_FILE_ATTRIBUTE_STANDARD_TYPE ","
                G_FILE_ATTRIBUTE_STANDARD_SIZE, G_FILE_QUERY_INFO_NOFOLLOW_SYMLINKS,
                G_PRIORITY_DEFAULT, cancel, callback, user);
          },
          [](GObject *object, GAsyncResult *result, GError **error) {
            return g_file_query_info_finish(G_FILE(object), result, error);
          }, stop), &g_object_unref);
}

static cardio::promise<void> require_new_destination(
    const std::filesystem::path &path, cardio::cancellation stop) {
  std::unique_ptr<GFile, decltype(&g_object_unref)> file(g_file_new_for_path(path.c_str()), &g_object_unref);
  try {
    co_await inspect_local(file.get(), stop);
  } catch (const cardio::gio::gio_error &error) {
    if (error.domain() == G_IO_ERROR && error.code() == G_IO_ERROR_NOT_FOUND) co_return;
    throw;
  }
  throw std::runtime_error("Local destination already exists");
}

static cardio::promise<std::unique_ptr<LocalStream>> open_local_source(
    const std::filesystem::path &path, cardio::cancellation stop) {
  auto stream = std::make_unique<LocalStream>();
  stream->file = g_file_new_for_path(path.c_str());
  const auto info = std::move(co_await inspect_local(stream->file, stop));
  if (g_file_info_get_file_type(info.get()) != G_FILE_TYPE_REGULAR)
    throw std::runtime_error("Local source is not a regular file");
  stream->size = static_cast<std::uint64_t>(g_file_info_get_size(info.get()));
  stream->input = G_INPUT_STREAM(co_await cardio::gio::submit<GFileInputStream *>(
      [file = stream->file](GCancellable *cancel, GAsyncReadyCallback callback, gpointer user) {
        g_file_read_async(file, G_PRIORITY_DEFAULT, cancel, callback, user);
      },
      [](GObject *object, GAsyncResult *result, GError **error) {
        return g_file_read_finish(G_FILE(object), result, error);
      }, stop));
  co_return stream;
}

static cardio::promise<std::unique_ptr<LocalStream>> create_local_temporary(
    const std::filesystem::path &path, cardio::cancellation stop) {
  auto stream = std::make_unique<LocalStream>();
  stream->file = g_file_new_for_path(path.c_str());
  stream->output = G_OUTPUT_STREAM(co_await cardio::gio::submit<GFileOutputStream *>(
      [file = stream->file](GCancellable *cancel, GAsyncReadyCallback callback, gpointer user) {
        g_file_create_async(file, G_FILE_CREATE_PRIVATE, G_PRIORITY_DEFAULT,
                            cancel, callback, user);
      },
      [](GObject *object, GAsyncResult *result, GError **error) {
        return g_file_create_finish(G_FILE(object), result, error);
      }, stop));
  co_return stream;
}

static cardio::promise<std::size_t> read_local(LocalStream &stream,
    std::span<std::byte> buffer, cardio::cancellation stop) {
  co_return co_await cardio::gio::read(stream.input, buffer, stop);
}

static cardio::promise<void> write_local(LocalStream &stream,
    std::span<const std::byte> buffer, cardio::cancellation stop) {
  const auto count = co_await cardio::gio::submit<std::size_t>(
      [output = stream.output, buffer](GCancellable *cancel, GAsyncReadyCallback callback, gpointer user) {
        g_output_stream_write_all_async(output, buffer.data(), buffer.size(),
                                        G_PRIORITY_DEFAULT, cancel, callback, user);
      },
      [](GObject *object, GAsyncResult *result, GError **error) {
        gsize count = 0;
        if (!g_output_stream_write_all_finish(G_OUTPUT_STREAM(object), result, &count, error))
          throw cardio::gio::gio_error(*error);
        return static_cast<std::size_t>(count);
      }, stop);
  if (count != buffer.size()) throw std::runtime_error("Short local write");
}

static cardio::promise<void> close_local(LocalStream &stream, cardio::cancellation stop) {
  if (stream.input) {
    co_await cardio::gio::submit<void>(
        [input = stream.input](GCancellable *cancel, GAsyncReadyCallback callback, gpointer user) {
          g_input_stream_close_async(input, G_PRIORITY_DEFAULT, cancel, callback, user);
        },
        [](GObject *object, GAsyncResult *result, GError **error) {
          if (!g_input_stream_close_finish(G_INPUT_STREAM(object), result, error))
            throw cardio::gio::gio_error(*error);
        }, stop);
  }
  if (stream.output) {
    co_await cardio::gio::submit<void>(
        [output = stream.output](GCancellable *cancel, GAsyncReadyCallback callback, gpointer user) {
          g_output_stream_close_async(output, G_PRIORITY_DEFAULT, cancel, callback, user);
        },
        [](GObject *object, GAsyncResult *result, GError **error) {
          if (!g_output_stream_close_finish(G_OUTPUT_STREAM(object), result, error))
            throw cardio::gio::gio_error(*error);
        }, stop);
  }
}

static cardio::promise<void> remove_local(const std::filesystem::path &path) {
  std::unique_ptr<GFile, decltype(&g_object_unref)> file(g_file_new_for_path(path.c_str()), &g_object_unref);
  co_await cardio::gio::submit<void>(
      [file = file.get()](GCancellable *cancel, GAsyncReadyCallback callback, gpointer user) {
        g_file_delete_async(file, G_PRIORITY_DEFAULT, cancel, callback, user);
      },
      [](GObject *object, GAsyncResult *result, GError **error) {
        if (!g_file_delete_finish(G_FILE(object), result, error))
          throw cardio::gio::gio_error(*error);
      }, {});
}

static cardio::promise<void> commit_local(const std::filesystem::path &temporary,
                                          const std::filesystem::path &destination,
                                          cardio::cancellation stop) {
  std::unique_ptr<GFile, decltype(&g_object_unref)> source(g_file_new_for_path(temporary.c_str()), &g_object_unref);
  std::unique_ptr<GFile, decltype(&g_object_unref)> target(g_file_new_for_path(destination.c_str()), &g_object_unref);
  co_await cardio::gio::submit<void>(
      [source = source.get(), target = target.get()](GCancellable *cancel, GAsyncReadyCallback callback, gpointer user) {
        g_file_move_async(source, target,
            static_cast<GFileCopyFlags>(G_FILE_COPY_NOFOLLOW_SYMLINKS | G_FILE_COPY_NO_FALLBACK_FOR_MOVE),
            G_PRIORITY_DEFAULT, cancel, nullptr, nullptr, callback, user);
      },
      [](GObject *object, GAsyncResult *result, GError **error) {
        if (!g_file_move_finish(G_FILE(object), result, error))
          throw cardio::gio::gio_error(*error);
      }, stop);
}
#endif

struct TransferSlot {
  std::shared_ptr<RemoteFileClient> client;
  ~TransferSlot() { if (client) client->end_transfer(); }
};

static cardio::promise<void> upload_one(
    const std::shared_ptr<RemoteFileClient> &client,
    const std::filesystem::path &local_path, const std::string &remote_path,
    std::optional<std::uint64_t> expected, const std::function<void(std::uint64_t)> &progress,
    cardio::cancellation stop) {
  if (co_await client->lstat_async(remote_path, stop))
    throw std::runtime_error("Remote destination already exists");
  auto local = std::move(co_await open_local_source(local_path, stop));
  if (expected && *expected != local->size)
    throw std::runtime_error("Local source size differs from expected size");
  std::string temporary;
  std::string staging;
  std::unique_ptr<RemoteFileWriter> writer;
  bool owned = false;
  std::exception_ptr failure;
  try {
    for (int attempt = 0; attempt < 16; ++attempt) {
      temporary = client->upload_temporary_path(remote_path, transfer_suffix());
      if (!co_await client->lstat_async(temporary, stop)) break;
      temporary.clear();
    }
    if (temporary.empty()) throw std::runtime_error("Cannot allocate remote temporary path");
    if (client->capabilities().upload_staging_directory) {
      // FTP STOR can truncate an existing file. Claim a fresh directory with
      // MKD first so a collision on the staging name never reaches STOR.
      co_await client->make_directory_async(temporary, 0700U, stop);
      staging = std::move(temporary);
      temporary = client->child_path(staging, "upload");
    }
    writer = std::move(co_await client->open_write_async(temporary, local->size, std::nullopt, stop));
    owned = !staging.empty() || writer->creation_state() == RemoteFileCreationState::created;
    const bool conditional_commit = client->capabilities().upload_commit;
    if (!owned && !conditional_commit)
      throw std::runtime_error("Remote temporary file ownership is unproven");
    std::array<std::byte, wx_transfer_chunk_size> buffer{};
    std::uint64_t transferred = 0;
    while (true) {
      stop.throw_if_cancellation_requested();
      const auto count = co_await read_local(*local, buffer, stop);
      if (count == 0) break;
      if (count > local->size - transferred)
        throw std::runtime_error("Local source grew during upload");
      co_await writer->write_all_async(std::span<const std::byte>(buffer.data(), count), stop);
      transferred += count;
      if (progress) progress(transferred);
    }
    if (transferred != local->size)
      throw std::runtime_error("Local source shrank during upload");
    co_await close_local(*local, stop);
    co_await writer->close_async(stop);
    if (conditional_commit) {
      owned = writer->creation_state() == RemoteFileCreationState::created;
      if (!owned) throw std::runtime_error("Server did not confirm exclusive creation");
    }
    stop.throw_if_cancellation_requested();
    if (co_await client->lstat_async(remote_path, stop))
      throw std::runtime_error("Remote destination already exists");
    // A failed reply does not prove whether the server performed the rename.
    // Once it starts, the old temporary name can be reused by another client.
    owned = false;
    if (conditional_commit) co_await client->commit_upload_async(temporary, remote_path, false, stop);
    else co_await client->rename_async(temporary, remote_path, stop);
  } catch (...) { failure = std::current_exception(); }
  if (failure) {
    std::string cleanup_error;
    try { co_await close_local(*local, {}); }
    catch (...) { cleanup_error = failure_text(std::current_exception()); }
    if (writer) {
      try { co_await writer->close_async({}); }
      catch (...) { if (cleanup_error.empty()) cleanup_error = failure_text(std::current_exception()); }
    }
    if (owned) {
      try { co_await client->remove_file_async(temporary, {}); }
      catch (...) { if (cleanup_error.empty()) cleanup_error = failure_text(std::current_exception()); }
    }
    if (!staging.empty()) {
      try { co_await client->remove_directory_async(staging, {}); }
      catch (...) { if (cleanup_error.empty()) cleanup_error = failure_text(std::current_exception()); }
    }
    if (!cleanup_error.empty())
      throw std::runtime_error(failure_text(failure) + "; cleanup failed: " + cleanup_error);
    std::rethrow_exception(failure);
  }
  if (!staging.empty()) co_await client->remove_directory_async(staging, {});
}

static cardio::promise<void> download_one(
    const std::shared_ptr<RemoteFileClient> &client,
    const std::filesystem::path &local_path, const std::string &remote_path,
    std::optional<std::uint64_t> expected, const std::function<void(std::uint64_t)> &progress,
    cardio::cancellation stop) {
  // Reject a known conflict before streaming. The final move must still
  // refuse replacement if another writer creates the name in the meantime.
  co_await require_new_destination(local_path, stop);
  auto reader = std::move(co_await client->open_read_async(remote_path, stop));
  auto temporary = local_path;
  std::unique_ptr<LocalStream> output;
  bool owned = false;
  std::exception_ptr failure;
  try {
    temporary += transfer_suffix();
    output = std::move(co_await create_local_temporary(temporary, stop));
    owned = true;
    std::array<std::byte, wx_transfer_chunk_size> buffer{};
    std::uint64_t transferred = 0;
    while (true) {
      stop.throw_if_cancellation_requested();
      const auto count = co_await reader->read_async(buffer, stop);
      if (count == 0) break;
      if (count > buffer.size() || count > std::numeric_limits<std::uint64_t>::max() - transferred ||
          (expected && count > *expected - transferred))
        throw std::runtime_error("Remote source exceeds expected size");
      co_await write_local(*output, std::span<const std::byte>(buffer.data(), count), stop);
      transferred += count;
      if (progress) progress(transferred);
    }
    if (expected && transferred != *expected)
      throw std::runtime_error("Remote source differs from expected size");
    co_await close_local(*output, stop);
    co_await reader->close_async(stop);
    stop.throw_if_cancellation_requested();
    // The move result can be ambiguous after cancellation. Keep the old name
    // rather than risk removing a newly created file at that path.
    owned = false;
    co_await commit_local(temporary, local_path, stop);
  } catch (...) { failure = std::current_exception(); }
  if (failure) {
    std::string cleanup_error;
    if (output) {
      try { co_await close_local(*output, {}); }
      catch (...) { cleanup_error = failure_text(std::current_exception()); }
    }
    try { co_await reader->close_async({}); }
    catch (...) { if (cleanup_error.empty()) cleanup_error = failure_text(std::current_exception()); }
    if (owned) {
      try { co_await remove_local(temporary); }
      catch (...) { if (cleanup_error.empty()) cleanup_error = failure_text(std::current_exception()); }
    }
    if (!cleanup_error.empty())
      throw std::runtime_error(failure_text(failure) + "; cleanup failed: " + cleanup_error);
    std::rethrow_exception(failure);
  }
}

cardio::promise<void> run_wx_transfer_job(
    std::shared_ptr<RemoteFileClient> client, bool upload,
    std::filesystem::path local_path, std::string remote_path,
    std::optional<std::uint64_t> size,
    std::function<void(std::uint64_t)> progress, cardio::cancellation stop) {
  if (!client || local_path.empty() || remote_path.empty())
    throw std::invalid_argument("Transfer paths and client are required");
  if (!client->try_begin_transfer())
    throw std::runtime_error("Remote client is already transferring");
  TransferSlot slot{client};
  if (upload) co_await upload_one(client, local_path, remote_path, size, progress, stop);
  else co_await download_one(client, local_path, remote_path, size, progress, stop);
}

} // namespace elder_terms
