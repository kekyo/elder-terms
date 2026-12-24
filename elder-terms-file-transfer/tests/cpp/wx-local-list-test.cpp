// elder-terms: A terminal application, inspired by personal computing in the 1990s.
// Copyright (c) Kouji Matsui. (@kekyo@mi.kekyo.net)
// Under MIT.
// https://github.com/kekyo/elder-terms/

#include "../../src/file-transfer/wx-local-list.h"

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <stdexcept>
#include <string>

static void expect(bool value, const char *message) {
  if (!value) throw std::runtime_error(message);
}

static cardio::promise<void> verify(const std::filesystem::path &root) {
  std::filesystem::create_directory(root / "empty");
  std::filesystem::create_directory(root / "z-directory");
  std::ofstream(root / "b-file") << "payload";
  std::ofstream(root / "a-empty");
  std::error_code link_error;
  std::filesystem::create_directory_symlink(root / "z-directory", root / "c-link", link_error);

  const auto entries = co_await elder_terms::list_wx_local_directory(root, {});
  expect(entries.size() == (link_error ? 4U : 5U), "all direct children must appear");
  expect(entries[0].path.filename() == "a-empty" && entries[0].regular &&
             !entries[0].directory && entries[0].size == 0,
         "empty file must be classified and sorted");
  expect(entries[1].path.filename() == "b-file" && entries[1].regular &&
             entries[1].size == 7, "regular file size must be reported");
  if (!link_error) {
    expect(entries[2].path.filename() == "c-link" && !entries[2].regular &&
               !entries[2].directory && entries[2].size == 0,
           "directory link must not be followed");
  }
  const auto &last = entries.back();
  expect(last.path.filename() == "z-directory" && last.directory &&
             !last.regular && last.size == 0, "real directory must be classified");

  const auto empty = co_await elder_terms::list_wx_local_directory(root / "empty", {});
  expect(empty.empty(), "empty directory must return an empty list");
  if (!link_error) {
    bool followed = false;
    try { (void)co_await elder_terms::list_wx_local_directory(root / "c-link", {}); }
    catch (const std::exception &) { followed = true; }
    expect(followed, "directory link must not be followed as the root");
  }

  cardio::cancellation_source cancel;
  (void)cancel.cancel();
  bool canceled = false;
  try { (void)co_await elder_terms::list_wx_local_directory(root, cancel.get_cancellation()); }
  catch (const cardio::canceled_exception &) { canceled = true; }
  expect(canceled, "pre-cancelled enumeration must fail");

  bool missing = false;
  try { (void)co_await elder_terms::list_wx_local_directory(root / "missing", {}); }
  catch (const std::exception &) { missing = true; }
  expect(missing, "missing directory must fail");
}

static cardio::promise<void> verify_windows_paths() {
#ifdef _WIN32
  if (const auto *unc = std::getenv("ELDER_TERMS_TEST_UNC_ROOT")) {
    const auto entries = co_await elder_terms::list_wx_local_directory(unc, {});
    const auto marker = std::find_if(entries.begin(), entries.end(), [](const auto &entry) {
      return entry.path.filename() == L"unc-marker.txt" && entry.regular && entry.size == 3;
    });
    expect(marker != entries.end(), "UNC share root must list its regular file");
  }
  if (const auto *read_only = std::getenv("ELDER_TERMS_TEST_READ_ONLY_PATH")) {
    const auto entries = co_await elder_terms::list_wx_local_directory(read_only, {});
    const auto marker = std::find_if(entries.begin(), entries.end(), [](const auto &entry) {
      return entry.path.filename() == L"read-only-marker.txt" && entry.regular;
    });
    expect(marker != entries.end(), "read-only directory must remain browseable");
  }
#endif
  co_return;
}

int main() {
  const auto stamp = std::chrono::steady_clock::now().time_since_epoch().count();
  const auto root = std::filesystem::temp_directory_path() /
                    ("elder-terms-wx-local-list-" + std::to_string(stamp));
  std::filesystem::create_directory(root);
#ifdef _WIN32
  cardio::dispatcher_group group;
  cardio::dispatcher_host_win32_auto dispatcher(group);
#else
  cardio::dispatcher_group_glib group;
  cardio::dispatcher_host_glib dispatcher(group);
#endif
  std::exception_ptr failure;
  auto body = [&]() -> cardio::promise<void> {
    try {
      co_await verify(root);
      co_await verify_windows_paths();
    }
    catch (...) { failure = std::current_exception(); }
    group.shutdown();
  };
  auto task = body();
  dispatcher.park();
  expect(task.try_result(), "local list test task should complete");
  std::filesystem::remove_all(root);
  if (failure) {
    try { std::rethrow_exception(failure); }
    catch (const std::exception &error) {
      std::fprintf(stderr, "wx-local-list-test: %s\n", error.what());
    }
    return 1;
  }
  return 0;
}
