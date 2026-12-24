// elder-terms: A terminal application, inspired by personal computing in the 1990s.
// Copyright (c) Kouji Matsui. (@kekyo@mi.kekyo.net)
// Under MIT.
// https://github.com/kekyo/elder-terms/

#include "../../src/file-transfer/wx-transfer-job.h"

#include <algorithm>
#include <chrono>
#include <cstddef>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <map>
#include <span>
#include <stdexcept>
#include <string>
#include <vector>

static void expect(bool condition, const char *message) {
  if (!condition) throw std::runtime_error(message);
}

static std::vector<std::byte> bytes(const std::string &text) {
  const auto *first = reinterpret_cast<const std::byte *>(text.data());
  return {first, first + text.size()};
}

static std::string text(const std::vector<std::byte> &value) {
  return {reinterpret_cast<const char *>(value.data()), value.size()};
}

class FakeClient;

class FakeReader final : public elder_terms::RemoteFileReader {
  std::vector<std::byte> value;
  std::size_t offset = 0;

public:
  explicit FakeReader(std::vector<std::byte> data) : value(std::move(data)) {}

  cardio::promise<std::size_t> read_async(std::span<std::byte> buffer,
                                          cardio::cancellation stop) override {
    stop.throw_if_cancellation_requested();
    const auto count = std::min(buffer.size(), value.size() - offset);
    std::copy_n(value.data() + offset, count, buffer.data());
    offset += count;
    co_return count;
  }

  cardio::promise<void> close_async(cardio::cancellation) override { co_return; }
};

class FakeWriter final : public elder_terms::RemoteFileWriter {
  std::vector<std::byte> *value;
  bool fail_write;

public:
  FakeWriter(std::vector<std::byte> *data, bool fail)
      : value(data), fail_write(fail) {}

  elder_terms::RemoteFileCreationState creation_state() const noexcept override {
    return elder_terms::RemoteFileCreationState::created;
  }

  cardio::promise<void> write_all_async(std::span<const std::byte> buffer,
                                         cardio::cancellation stop) override {
    stop.throw_if_cancellation_requested();
    value->insert(value->end(), buffer.begin(), buffer.end());
    if (fail_write) throw std::runtime_error("injected remote write failure");
    co_return;
  }

  cardio::promise<void> close_async(cardio::cancellation) override { co_return; }
};

class FakeClient final : public elder_terms::RemoteFileClient {
public:
  std::map<std::string, std::vector<std::byte>> files;
  bool occupied = false;
  bool fail_write = false;
  bool foreign_on_open = false;
  bool collide_on_commit = false;

  elder_terms::RemoteFileCapabilities capabilities() const noexcept override {
    return {};
  }

  cardio::promise<elder_terms::RemoteDirectorySnapshot> load_directory_async(
      std::string, cardio::cancellation) override {
    throw std::logic_error("directory listing is unused");
    co_return {};
  }

  cardio::promise<std::optional<elder_terms::RemoteFileAttributes>> lstat_async(
      std::string path, cardio::cancellation stop) override {
    stop.throw_if_cancellation_requested();
    const auto found = files.find(path);
    if (found == files.end()) co_return std::nullopt;
    elder_terms::RemoteFileAttributes attributes;
    attributes.name = path;
    attributes.path = path;
    attributes.type = elder_terms::RemoteFileType::regular;
    attributes.size = found->second.size();
    co_return attributes;
  }

  cardio::promise<std::string> read_link_async(
      std::string, cardio::cancellation) override {
    throw std::logic_error("links are unused");
    co_return {};
  }

  cardio::promise<void> make_directory_async(
      std::string, std::optional<std::uint32_t>, cardio::cancellation) override {
    throw std::logic_error("directories are unused");
    co_return;
  }

  cardio::promise<void> remove_file_async(
      std::string path, cardio::cancellation) override {
    if (!files.erase(path)) throw std::runtime_error("missing temporary file");
    co_return;
  }

  cardio::promise<void> remove_directory_async(
      std::string, cardio::cancellation) override {
    throw std::logic_error("directories are unused");
    co_return;
  }

  cardio::promise<void> rename_async(
      std::string source, std::string destination, cardio::cancellation stop) override {
    stop.throw_if_cancellation_requested();
    if (collide_on_commit) files[destination] = bytes("FOREIGN");
    if (files.contains(destination)) throw std::runtime_error("destination exists");
    files[destination] = std::move(files.at(source));
    files.erase(source);
    co_return;
  }

  cardio::promise<void> make_symbolic_link_async(
      std::string, std::string, cardio::cancellation) override {
    throw std::logic_error("links are unused");
    co_return;
  }

  cardio::promise<void> set_attributes_async(
      std::string, elder_terms::RemoteFileAttributes,
      cardio::cancellation) override { co_return; }

  cardio::promise<std::unique_ptr<elder_terms::RemoteFileReader>> open_read_async(
      std::string path, cardio::cancellation stop) override {
    stop.throw_if_cancellation_requested();
    co_return std::make_unique<FakeReader>(files.at(path));
  }

  cardio::promise<std::unique_ptr<elder_terms::RemoteFileWriter>> open_write_async(
      std::string path, std::uint64_t, std::optional<std::uint32_t>,
      cardio::cancellation stop) override {
    stop.throw_if_cancellation_requested();
    if (foreign_on_open) {
      files[path] = bytes("FOREIGN");
      throw std::runtime_error("another client created the temporary path");
    }
    if (files.contains(path)) throw std::runtime_error("temporary path exists");
    auto &file = files[path];
    co_return std::make_unique<FakeWriter>(&file, fail_write);
  }

  bool try_begin_transfer() override {
    if (occupied) return false;
    occupied = true;
    return true;
  }

  void end_transfer() override { occupied = false; }
};

static void write_file(const std::filesystem::path &path, const std::string &value) {
  std::ofstream output(path, std::ios::binary);
  output << value;
  expect(output.good(), "fixture write failed");
}

static std::string read_file(const std::filesystem::path &path) {
  std::ifstream input(path, std::ios::binary);
  return {std::istreambuf_iterator<char>(input), {}};
}

static cardio::promise<void> verify_transfers(const std::filesystem::path &root) {
  auto client = std::make_shared<FakeClient>();
  const auto source = root / std::filesystem::path(u8"日本語-source.bin");
  const auto destination = root / std::filesystem::path(u8"日本語-download.bin");
  const std::string payload(168035, 'x');
  write_file(source, payload);
  std::vector<std::uint64_t> sent;
  co_await elder_terms::run_wx_transfer_job(client, true, source,
      "/remote/upload.bin", std::nullopt,
      [&sent](std::uint64_t count) { sent.push_back(count); }, {});
  expect(client->files.contains("/remote/upload.bin") &&
             text(client->files.at("/remote/upload.bin")) == payload &&
             sent == std::vector<std::uint64_t>({65536, 131072, 168035}) &&
             !client->occupied && client->files.size() == 1,
         "upload must commit complete data and cumulative progress");
  std::vector<std::uint64_t> received;
  co_await elder_terms::run_wx_transfer_job(client, false, destination,
      "/remote/upload.bin", payload.size(),
      [&received](std::uint64_t count) { received.push_back(count); }, {});
  expect(read_file(destination) == payload && received == sent && !client->occupied,
         "download must commit complete data and cumulative progress");

  write_file(destination, "KEEP");
  bool rejected = false;
  try {
    co_await elder_terms::run_wx_transfer_job(client, false, destination,
        "/remote/upload.bin", payload.size(), {}, {});
  } catch (...) { rejected = true; }
  expect(rejected && read_file(destination) == "KEEP",
         "download must not replace an existing file");
  for (const auto &entry : std::filesystem::directory_iterator(root))
    expect(entry.path() == source || entry.path() == destination,
           "an existing destination must not leave a partial file");
  rejected = false;
  try {
    co_await elder_terms::run_wx_transfer_job(client, true, source,
        "/remote/upload.bin", payload.size(), {}, {});
  } catch (...) { rejected = true; }
  expect(rejected && text(client->files.at("/remote/upload.bin")) == payload,
         "upload must not replace an existing file");

  client->fail_write = true;
  rejected = false;
  try {
    co_await elder_terms::run_wx_transfer_job(client, true, source,
        "/remote/fail.bin", payload.size(), {}, {});
  } catch (...) { rejected = true; }
  expect(rejected && !client->files.contains("/remote/fail.bin") &&
             client->files.size() == 1 && !client->occupied,
         "failed upload must remove only its owned temporary file");
  client->fail_write = false;

  client->foreign_on_open = true;
  rejected = false;
  try {
    co_await elder_terms::run_wx_transfer_job(client, true, source,
        "/remote/foreign.bin", payload.size(), {}, {});
  } catch (...) { rejected = true; }
  const auto foreign = std::find_if(client->files.begin(), client->files.end(),
      [](const auto &item) { return item.first.starts_with("/remote/foreign.bin."); });
  expect(rejected && client->files.size() == 2 && foreign != client->files.end() &&
             text(foreign->second) == "FOREIGN",
         "failed exclusive open must not delete an unowned temporary file");
  client->foreign_on_open = false;

  client->collide_on_commit = true;
  rejected = false;
  try {
    co_await elder_terms::run_wx_transfer_job(client, true, source,
        "/remote/collision.bin", payload.size(), {}, {});
  } catch (...) { rejected = true; }
  expect(rejected && text(client->files.at("/remote/collision.bin")) == "FOREIGN",
         "concurrent destination creation must not be overwritten");
  client->collide_on_commit = false;

  cardio::cancellation_source cancel;
  rejected = false;
  try {
    co_await elder_terms::run_wx_transfer_job(client, false, root / "cancel.bin",
        "/remote/upload.bin", payload.size(),
        [&cancel](std::uint64_t) { (void)cancel.cancel(); }, cancel.get_cancellation());
  } catch (const cardio::canceled_exception &) { rejected = true; }
  expect(rejected && !std::filesystem::exists(root / "cancel.bin") && !client->occupied,
         "cancelled download must remove its temporary file");
}

int main() {
  const auto stamp = std::chrono::steady_clock::now().time_since_epoch().count();
  const auto root = std::filesystem::temp_directory_path() /
                    ("elder-terms-wx-transfer-" + std::to_string(stamp));
  std::filesystem::create_directories(root);
#ifdef _WIN32
  cardio::dispatcher_group group;
  cardio::dispatcher_host_win32_auto dispatcher(group);
#else
  cardio::dispatcher_group_glib group;
  cardio::dispatcher_host_glib dispatcher(group);
#endif
  std::exception_ptr failure;
  auto body = [&]() -> cardio::promise<void> {
    try { co_await verify_transfers(root); }
    catch (...) { failure = std::current_exception(); }
    group.shutdown();
  };
  auto task = body();
  dispatcher.park();
  task.unsafe_result();
  std::filesystem::remove_all(root);
  if (failure) {
    try { std::rethrow_exception(failure); }
    catch (const std::exception &error) {
      std::fprintf(stderr, "wx-transfer-job-test: %s\n", error.what());
    }
    return 1;
  }
  return 0;
}
