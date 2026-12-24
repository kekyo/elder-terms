// elder-terms: A terminal application, inspired by personal computing in the 1990s.
// Copyright (c) Kouji Matsui. (@kekyo@mi.kekyo.net)
// Under MIT.
// https://github.com/kekyo/elder-terms/

#include "../../src/wx/wx-modem-transfer.h"

#include <algorithm>
#include <chrono>
#include <deque>
#include <filesystem>
#include <fstream>
#include <stdexcept>

static void expect(bool condition, const char *message) {
  if (!condition) throw std::runtime_error(message);
}

static cardio::promise<void> verify_xmodem_send(const std::filesystem::path &root) {
  const auto source = root / "source.bin";
  { std::ofstream file(source, std::ios::binary); file << "portable modem data"; }
  std::deque<std::uint8_t> incoming{'C'};
  std::vector<std::uint8_t> wire;
  std::vector<std::uint8_t> pending;
  elder_terms::TerminalTransferTransport transport;
  transport.now_ms = [] {
    return static_cast<std::uint64_t>(std::chrono::duration_cast<std::chrono::milliseconds>(
        std::chrono::steady_clock::now().time_since_epoch()).count());
  };
  transport.send = [&](std::span<const std::uint8_t> data, std::uint32_t,
                       std::size_t &written, cardio::cancellation stop)
      -> cardio::promise<void> {
    stop.throw_if_cancellation_requested();
    wire.insert(wire.end(), data.begin(), data.end());
    pending.insert(pending.end(), data.begin(), data.end());
    if (!pending.empty() && pending.front() == 0x01 && pending.size() >= 133) {
      incoming.push_back(0x06);
      pending.erase(pending.begin(), pending.begin() + 133);
    }
    if (!pending.empty() && pending.front() == 0x04) {
      incoming.push_back(0x06);
      pending.erase(pending.begin());
    }
    written = data.size();
    co_return;
  };
  transport.recv = [&](std::span<std::uint8_t> data, std::uint32_t,
                       std::size_t &read, cardio::cancellation stop)
      -> cardio::promise<void> {
    stop.throw_if_cancellation_requested();
    if (incoming.empty()) throw xyzm_async_timeout_error("unexpected receive");
    data.front() = incoming.front();
    incoming.pop_front();
    read = 1;
    co_return;
  };
  elder_terms::WxModemTransferRequest request;
  request.protocol = elder_terms::TerminalTransferProtocol::xmodem;
  request.options.xmodem_packet_size = elder_terms::TerminalTransferXmodemPacketSize::bytes_128;
  request.source_files = {source};
  const auto report = co_await elder_terms::run_wx_modem_transfer_async(
      std::move(request), std::move(transport), {});
  expect(report.completed_files == 1, "XMODEM should complete one file");
  expect(wire.size() >= 133 && wire.front() == 0x01 &&
             std::equal(wire.begin() + 3, wire.begin() + 22, "portable modem data"),
         "XMODEM should transmit the source bytes");
}

static cardio::promise<void> verify_receive_rejects_existing_file(
    const std::filesystem::path &root) {
  const auto destination = root / "existing.bin";
  { std::ofstream file(destination, std::ios::binary); file << "keep this file"; }
  std::deque<std::uint8_t> incoming;
  std::vector<std::uint8_t> frame{0x01, 0x01, 0xfe};
  frame.insert(frame.end(), 128, 'R');
  frame.push_back(static_cast<std::uint8_t>(128 * 'R'));
  elder_terms::TerminalTransferTransport transport;
  transport.now_ms = [] {
    return static_cast<std::uint64_t>(std::chrono::duration_cast<std::chrono::milliseconds>(
        std::chrono::steady_clock::now().time_since_epoch()).count());
  };
  transport.send = [&](std::span<const std::uint8_t> data, std::uint32_t,
                       std::size_t &written, cardio::cancellation stop)
      -> cardio::promise<void> {
    stop.throw_if_cancellation_requested();
    if (std::find(data.begin(), data.end(), 0x15) != data.end())
      incoming.insert(incoming.end(), frame.begin(), frame.end());
    written = data.size();
    co_return;
  };
  transport.recv = [&](std::span<std::uint8_t> data, std::uint32_t,
                       std::size_t &read, cardio::cancellation stop)
      -> cardio::promise<void> {
    stop.throw_if_cancellation_requested();
    if (incoming.empty()) throw xyzm_async_timeout_error("unexpected receive");
    read = std::min(data.size(), incoming.size());
    for (std::size_t index = 0; index < read; ++index) {
      data[index] = incoming.front();
      incoming.pop_front();
    }
    co_return;
  };
  elder_terms::WxModemTransferRequest request;
  request.protocol = elder_terms::TerminalTransferProtocol::xmodem;
  request.direction = elder_terms::TerminalTransferDirection::receive;
  request.options.xmodem_checksum_mode =
      elder_terms::TerminalTransferXmodemChecksumMode::checksum;
  request.receive_path = destination;
  bool failed = false;
  try {
    co_await elder_terms::run_wx_modem_transfer_async(
        std::move(request), std::move(transport), {});
  } catch (const std::exception &error) {
    failed = std::string(error.what()).find("destination already exists") != std::string::npos;
  }
  std::ifstream file(destination, std::ios::binary);
  const std::string preserved(std::istreambuf_iterator<char>(file), {});
  expect(failed && preserved == "keep this file",
         "XMODEM must not overwrite an existing destination");
}

int main() {
  const auto stamp = std::chrono::steady_clock::now().time_since_epoch().count();
  const auto root = std::filesystem::temp_directory_path() /
                    ("elder-terms-wx-modem-" + std::to_string(stamp));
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
    try {
      co_await verify_xmodem_send(root);
      co_await verify_receive_rejects_existing_file(root);
    }
    catch (...) { failure = std::current_exception(); }
    group.shutdown();
  };
  auto task = body();
  dispatcher.park();
  expect(task.try_result(), "MODEM test task should complete");
  std::filesystem::remove_all(root);
  if (failure) std::rethrow_exception(failure);
}
