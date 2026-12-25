// elder-terms: A terminal application, inspired by personal computing in the 1990s.
// Copyright (c) Kouji Matsui. (@kekyo@mi.kekyo.net)
// Under MIT.
// https://github.com/kekyo/elder-terms/

#ifndef _WIN32
#include <gio/gio.h>
#endif
#include "wx-local-list.h"

#include <algorithm>
#include <cwctype>
#include <memory>
#include <stdexcept>
#include <string_view>
#include <system_error>
#include <utility>

#ifdef _WIN32
#include <windows.h>
#endif

namespace elder_terms {

static void sort_local_items(std::vector<WxLocalItem> &items) {
  std::sort(items.begin(), items.end(), [](const auto &left, const auto &right) {
    return left.path < right.path;
  });
}

#ifdef _WIN32
static bool is_unc_share_root(const std::filesystem::path &directory) {
  auto name = directory.native();
  std::replace(name.begin(), name.end(), L'/', L'\\');
  std::wstring_view remaining(name);
  if (remaining.size() >= 8 && remaining.substr(0, 4) == L"\\\\?\\" &&
      std::towupper(remaining[4]) == L'U' &&
      std::towupper(remaining[5]) == L'N' &&
      std::towupper(remaining[6]) == L'C' && remaining[7] == L'\\') {
    remaining.remove_prefix(8);
  } else if (remaining.size() >= 3 && remaining.substr(0, 2) == L"\\\\" &&
             remaining[2] != L'?' && remaining[2] != L'.') {
    remaining.remove_prefix(2);
  } else {
    return false;
  }
  const auto server_end = remaining.find(L'\\');
  if (server_end == std::wstring_view::npos || server_end == 0) return false;
  remaining.remove_prefix(server_end + 1);
  const auto share_end = remaining.find(L'\\');
  return !remaining.empty() && remaining.front() != L'\\' &&
      (share_end == std::wstring_view::npos ||
       remaining.find_first_not_of(L'\\', share_end) == std::wstring_view::npos);
}

struct WinListWork {
  cardio::promise_source<std::vector<WxLocalItem>> source;
  std::filesystem::path directory;
  cardio::cancellation stop;
};

static std::vector<WxLocalItem> list_win_directory(
    const std::filesystem::path &directory, cardio::cancellation stop) {
  stop.throw_if_cancellation_requested();
  // GetFileAttributesW rejects a UNC share root even when its contents are
  // readable. FindFirstFileExW with a wildcard validates that root instead.
  if (!is_unc_share_root(directory)) {
    const DWORD root_attributes = GetFileAttributesW(directory.c_str());
    if (root_attributes == INVALID_FILE_ATTRIBUTES)
      throw std::system_error(static_cast<int>(GetLastError()), std::system_category(),
                              "Read local directory attributes");
    if (!(root_attributes & FILE_ATTRIBUTE_DIRECTORY) ||
        (root_attributes & FILE_ATTRIBUTE_REPARSE_POINT))
      throw std::runtime_error("Local path is not a real directory");
  }

  auto pattern = directory / L"*";
  WIN32_FIND_DATAW data{};
  HANDLE search = FindFirstFileExW(pattern.c_str(), FindExInfoBasic, &data,
                                   FindExSearchNameMatch, nullptr, 0);
  if (search == INVALID_HANDLE_VALUE) {
    const DWORD error = GetLastError();
    if (error == ERROR_FILE_NOT_FOUND) return {};
    throw std::system_error(static_cast<int>(error), std::system_category(),
                            "Enumerate local directory");
  }
  struct SearchGuard {
    HANDLE handle;
    ~SearchGuard() { FindClose(handle); }
  } guard{search};

  std::vector<WxLocalItem> items;
  for (;;) {
    stop.throw_if_cancellation_requested();
    if (std::wcscmp(data.cFileName, L".") != 0 &&
        std::wcscmp(data.cFileName, L"..") != 0) {
      const bool special = (data.dwFileAttributes & FILE_ATTRIBUTE_REPARSE_POINT) != 0;
      const bool directory_entry = !special &&
          (data.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) != 0;
      const bool regular = !special && !directory_entry &&
          (data.dwFileAttributes & FILE_ATTRIBUTE_DEVICE) == 0;
      const auto size = regular ?
          (static_cast<std::uint64_t>(data.nFileSizeHigh) << 32) |
              static_cast<std::uint64_t>(data.nFileSizeLow) : 0;
      items.push_back({directory / data.cFileName, directory_entry, regular, size});
    }
    if (FindNextFileW(search, &data)) continue;
    const DWORD error = GetLastError();
    if (error != ERROR_NO_MORE_FILES)
      throw std::system_error(static_cast<int>(error), std::system_category(),
                              "Read next local directory entry");
    break;
  }
  stop.throw_if_cancellation_requested();
  sort_local_items(items);
  return items;
}

static void CALLBACK complete_win_list(PTP_CALLBACK_INSTANCE, void *context) {
  std::unique_ptr<WinListWork> work(static_cast<WinListWork *>(context));
  try {
    (void)work->source.try_resolve(list_win_directory(work->directory, work->stop));
  } catch (...) {
    (void)work->source.try_reject(std::current_exception());
  }
}

cardio::promise<std::vector<WxLocalItem>> list_wx_local_directory(
    std::filesystem::path directory, cardio::cancellation stop) {
  stop.throw_if_cancellation_requested();
  auto work = std::make_unique<WinListWork>();
  work->directory = std::move(directory);
  work->stop = stop;
  auto result = work->source.get_promise();
  if (!TrySubmitThreadpoolCallback(complete_win_list, work.get(), nullptr))
    throw std::system_error(static_cast<int>(GetLastError()), std::system_category(),
                            "Submit local directory enumeration");
  (void)work.release();
  return result;
}
#else
struct GioObjectDeleter {
  void operator()(void *value) const { if (value) g_object_unref(value); }
};
template <typename T> using GioObject = std::unique_ptr<T, GioObjectDeleter>;
struct GioListDeleter {
  void operator()(GList *value) const { g_list_free_full(value, g_object_unref); }
};

static cardio::promise<GFileInfo *> query_directory_info(
    GFile *file, cardio::cancellation stop) {
  co_return co_await cardio::gio::submit<GFileInfo *>(
      [file](GCancellable *cancel, GAsyncReadyCallback callback, gpointer user) {
        g_file_query_info_async(file, G_FILE_ATTRIBUTE_STANDARD_TYPE ","
            G_FILE_ATTRIBUTE_STANDARD_IS_SYMLINK,
            G_FILE_QUERY_INFO_NOFOLLOW_SYMLINKS, G_PRIORITY_DEFAULT,
            cancel, callback, user);
      },
      [](GObject *object, GAsyncResult *result, GError **error) {
        return g_file_query_info_finish(G_FILE(object), result, error);
      }, stop);
}

static cardio::promise<GFileEnumerator *> open_enumerator(
    GFile *file, cardio::cancellation stop) {
  co_return co_await cardio::gio::submit<GFileEnumerator *>(
      [file](GCancellable *cancel, GAsyncReadyCallback callback, gpointer user) {
        g_file_enumerate_children_async(file, G_FILE_ATTRIBUTE_STANDARD_NAME ","
            G_FILE_ATTRIBUTE_STANDARD_TYPE ","
            G_FILE_ATTRIBUTE_STANDARD_IS_SYMLINK ","
            G_FILE_ATTRIBUTE_STANDARD_SIZE "," G_FILE_ATTRIBUTE_TIME_MODIFIED,
            G_FILE_QUERY_INFO_NOFOLLOW_SYMLINKS, G_PRIORITY_DEFAULT,
            cancel, callback, user);
      },
      [](GObject *object, GAsyncResult *result, GError **error) {
        return g_file_enumerate_children_finish(G_FILE(object), result, error);
      }, stop);
}

static cardio::promise<GList *> next_entries(
    GFileEnumerator *enumerator, cardio::cancellation stop) {
  co_return co_await cardio::gio::submit<GList *>(
      [enumerator](GCancellable *cancel, GAsyncReadyCallback callback, gpointer user) {
        g_file_enumerator_next_files_async(enumerator, 64, G_PRIORITY_DEFAULT,
                                           cancel, callback, user);
      },
      [](GObject *object, GAsyncResult *result, GError **error) {
        return g_file_enumerator_next_files_finish(G_FILE_ENUMERATOR(object), result, error);
      }, stop);
}

static cardio::promise<void> close_enumerator(GFileEnumerator *enumerator) {
  co_await cardio::gio::submit<void>(
      [enumerator](GCancellable *cancel, GAsyncReadyCallback callback, gpointer user) {
        g_file_enumerator_close_async(enumerator, G_PRIORITY_DEFAULT,
                                      cancel, callback, user);
      },
      [](GObject *object, GAsyncResult *result, GError **error) {
        if (!g_file_enumerator_close_finish(G_FILE_ENUMERATOR(object), result, error))
          throw cardio::gio::gio_error(*error);
      }, {});
}

cardio::promise<std::vector<WxLocalItem>> list_wx_local_directory(
    std::filesystem::path directory, cardio::cancellation stop) {
  stop.throw_if_cancellation_requested();
  GioObject<GFile> file(g_file_new_for_path(directory.c_str()));
  GioObject<GFileInfo> root(co_await query_directory_info(file.get(), stop));
  if (g_file_info_get_file_type(root.get()) != G_FILE_TYPE_DIRECTORY ||
      g_file_info_get_is_symlink(root.get()))
    throw std::runtime_error("Local path is not a real directory");
  GioObject<GFileEnumerator> enumerator(co_await open_enumerator(file.get(), stop));
  std::vector<WxLocalItem> items;
  std::exception_ptr failure;
  try {
    for (;;) {
      stop.throw_if_cancellation_requested();
      std::unique_ptr<GList, GioListDeleter> batch(co_await next_entries(enumerator.get(), stop));
      if (!batch) break;
      for (auto *link = batch.get(); link; link = link->next) {
        stop.throw_if_cancellation_requested();
        auto *info = G_FILE_INFO(link->data);
        const char *name = g_file_info_get_name(info);
        if (!name || !*name || std::string(name) == "." || std::string(name) == "..") continue;
        const bool special = g_file_info_get_is_symlink(info) ||
            g_file_info_get_file_type(info) == G_FILE_TYPE_SYMBOLIC_LINK;
        const bool directory_entry = !special &&
            g_file_info_get_file_type(info) == G_FILE_TYPE_DIRECTORY;
        const bool regular = !special &&
            g_file_info_get_file_type(info) == G_FILE_TYPE_REGULAR;
        const auto raw_size = regular ? g_file_info_get_size(info) : 0;
        if (raw_size < 0) throw std::runtime_error("Invalid local file size");
        items.push_back({directory / name, directory_entry, regular,
                         static_cast<std::uint64_t>(raw_size),
                         g_file_info_has_attribute(info, G_FILE_ATTRIBUTE_TIME_MODIFIED)
                             ? std::optional<std::int64_t>(g_file_info_get_attribute_uint64(info, G_FILE_ATTRIBUTE_TIME_MODIFIED))
                             : std::nullopt});
      }
    }
  } catch (...) { failure = std::current_exception(); }
  try { co_await close_enumerator(enumerator.get()); }
  catch (...) { if (!failure) failure = std::current_exception(); }
  if (failure) std::rethrow_exception(failure);
  sort_local_items(items);
  co_return items;
}
#endif

} // namespace elder_terms
