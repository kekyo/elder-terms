// elder-terms: A terminal application, inspired by personal computing in the 1990s.
// Copyright (c) Kouji Matsui. (@kekyo@mi.kekyo.net)
// Under MIT.
// https://github.com/kekyo/elder-terms/

#include <winsock2.h>
#include <libssh/sftp.h>

#include "sftp-win32.h"
#include "../../../elder-terms-file-transfer/src/file-transfer/remote-file-client.h"
#include <algorithm>
#include <array>
#include <cstring>
#include <utility>

namespace elder_terms {

// The terminal and SFTP channels share a nonblocking libssh session on the
// window thread. Never switch that session into blocking mode for file calls.
// Version 3 packets: https://datatracker.ietf.org/doc/html/draft-ietf-secsh-filexfer-02
class SftpPacket {
  std::size_t cursor = 0;

  void require(std::size_t count) const {
    if (count > bytes.size() - cursor) throw RemoteFileError("Truncated SFTP reply", true);
  }

public:
  std::vector<unsigned char> bytes;

  void put(std::uint32_t value) {
    for (int shift : {24, 16, 8, 0}) bytes.push_back(static_cast<unsigned char>(value >> shift));
  }
  void offset(std::uint64_t value) {
    put(static_cast<std::uint32_t>(value >> 32));
    put(static_cast<std::uint32_t>(value));
  }
  void put(const std::string &value) {
    if (value.size() > 1024 * 1024) throw std::length_error("SFTP string too long");
    put(static_cast<std::uint32_t>(value.size()));
    bytes.insert(bytes.end(), value.begin(), value.end());
  }
  std::uint32_t number() {
    require(4);
    std::uint32_t value = 0;
    for (int i = 0; i < 4; ++i) value = (value << 8) | bytes[cursor++];
    return value;
  }
  std::string text() {
    const auto length = number();
    require(length);
    const auto *start = reinterpret_cast<const char *>(bytes.data() + cursor);
    cursor += length;
    return std::string(start, length);
  }
  void attributes(RemoteFileAttributes &item) {
    const auto mask = number();
    if (mask & SSH_FILEXFER_ATTR_SIZE) {
      const auto high = static_cast<std::uint64_t>(number());
      item.size = (high << 32) | number();
    }
    if (mask & SSH_FILEXFER_ATTR_UIDGID) { number(); number(); }
    if (mask & SSH_FILEXFER_ATTR_PERMISSIONS) {
      item.permissions = number();
      switch (*item.permissions & 0170000) {
        case 0100000: item.type = RemoteFileType::regular; break;
        case 0040000: item.type = RemoteFileType::directory; break;
        case 0120000: item.type = RemoteFileType::symbolic_link; break;
      }
    }
    if (mask & SSH_FILEXFER_ATTR_ACMODTIME) {
      item.access_time_unix_seconds = number();
      item.modification_time_unix_seconds = number();
    }
    if (mask & SSH_FILEXFER_ATTR_EXTENDED)
      for (auto count = number(); count; --count) { text(); text(); }
  }

  bool reply(unsigned char expected, std::uint32_t id, int acceptable) {
    require(5);
    const auto type = bytes[cursor++];
    if (number() != id) throw RemoteFileError("Unexpected SFTP response or version", true);
    if (type == SSH_FXP_STATUS) {
      const auto status = number();
      if (acceptable >= 0 && status == static_cast<std::uint32_t>(acceptable)) return false;
      if (status != SSH_FX_OK || expected != SSH_FXP_STATUS)
        throw RemoteFileError("SFTP status " + std::to_string(status) + ": " + text(), false);
    }
    if (type != expected) throw RemoteFileError("Unexpected SFTP packet type", true);
    return true;
  }
};

class ChannelSftpClient final : public RemoteFileClient,
                                public std::enable_shared_from_this<ChannelSftpClient> {
  class File;
  TerminalTransport stream;
  std::uint32_t sequence = 0;
  bool busy = false;
  bool usable = true;

  cardio::promise<void> receive(std::span<unsigned char> buffer, cardio::cancellation stop) {
    while (!buffer.empty()) {
      const auto count = co_await stream.read(buffer, stop);
      if (!count) throw RemoteFileError("SFTP channel closed", true);
      buffer = buffer.subspan(count);
    }
  }

  // Only one request is outstanding. A partial packet cannot be reused by a
  // later operation after cancellation, even if the SSH shell remains open.
  cardio::promise<bool> request(unsigned char type, SftpPacket &packet, unsigned char reply,
                                cardio::cancellation stop, int acceptable = -1) {
    stop.throw_if_cancellation_requested();
    if (!usable) throw RemoteFileError("SFTP channel requires reopening", true);
    const auto id = type == SSH_FXP_INIT ? 3U : ++sequence;
    SftpPacket outgoing;
    outgoing.put(static_cast<std::uint32_t>(5 + packet.bytes.size()));
    outgoing.bytes.push_back(type);
    outgoing.put(id);
    outgoing.bytes.insert(outgoing.bytes.end(), packet.bytes.begin(), packet.bytes.end());
    usable = false;
    co_await stream.write(outgoing.bytes, stop);
    SftpPacket header;
    header.bytes.resize(4);
    co_await receive(header.bytes, stop);
    const auto length = header.number();
    if (length < 5 || length > 4 * 1024 * 1024)
      throw RemoteFileError("Invalid SFTP packet length", true);
    packet = {};
    packet.bytes.resize(length);
    co_await receive(packet.bytes, stop);
    usable = true;
    co_return packet.reply(reply, id, acceptable);
  }

  cardio::promise<void> release(std::string handle, cardio::cancellation stop) {
    SftpPacket packet;
    packet.put(handle);
    co_await request(SSH_FXP_CLOSE, packet, SSH_FXP_STATUS, stop);
  }

  cardio::promise<std::string> open(std::string path, bool write, cardio::cancellation stop) {
    SftpPacket packet;
    packet.put(path);
    packet.put(write ? SSH_FXF_WRITE | SSH_FXF_CREAT | SSH_FXF_EXCL : SSH_FXF_READ);
    packet.put(write ? SSH_FILEXFER_ATTR_PERMISSIONS : 0);
    if (write) packet.put(0600);
    co_await request(SSH_FXP_OPEN, packet, SSH_FXP_HANDLE, stop);
    co_return packet.text();
  }

public:
  explicit ChannelSftpClient(TerminalTransport channel) : stream(std::move(channel)) {}

  cardio::promise<void> initialize(cardio::cancellation stop) {
    SftpPacket packet;
    co_await request(SSH_FXP_INIT, packet, SSH_FXP_VERSION, stop);
  }

  RemoteFileCapabilities capabilities() const noexcept override { return {}; }
  bool try_begin_transfer() override { return !std::exchange(busy, true); }
  void end_transfer() override { busy = false; }

  cardio::promise<RemoteDirectorySnapshot> load_directory_async(
      std::string path, cardio::cancellation stop) override {
    RemoteDirectorySnapshot result;
    SftpPacket resolved;
    resolved.put(path);
    co_await request(SSH_FXP_REALPATH, resolved, SSH_FXP_NAME, stop);
    if (resolved.number() != 1) throw RemoteFileError("Invalid remote path", false);
    result.canonical_path = resolved.text();
    SftpPacket directory;
    directory.put(result.canonical_path);
    co_await request(SSH_FXP_OPENDIR, directory, SSH_FXP_HANDLE, stop);
    auto handle = directory.text();
    std::exception_ptr failure;
    try {
      for (;;) {
        SftpPacket listing;
        listing.put(handle);
        if (!(co_await request(SSH_FXP_READDIR, listing, SSH_FXP_NAME, stop, SSH_FX_EOF))) break;
        auto count = listing.number();
        if (!count) throw RemoteFileError("Empty SFTP directory packet", false);
        for (; count; --count) {
          RemoteFileAttributes item;
          item.name = listing.text();
          listing.text(); // v3 longname is display text, never a file identity.
          listing.attributes(item);
          if (item.name == "." || item.name == "..") continue;
          item.path = child_path(result.canonical_path, item.name);
          result.entries.emplace_back(std::move(item));
        }
      }
    } catch (...) {
      failure = std::current_exception();
    }
    if (usable) co_await release(handle, stop);
    if (failure) std::rethrow_exception(failure);
    co_return result;
  }

  cardio::promise<std::optional<RemoteFileAttributes>> lstat_async(
      std::string path, cardio::cancellation stop) override {
    SftpPacket packet;
    packet.put(path);
    if (!(co_await request(SSH_FXP_LSTAT, packet, SSH_FXP_ATTRS, stop, SSH_FX_NO_SUCH_FILE)))
      co_return std::nullopt;
    RemoteFileAttributes item;
    item.path = path;
    item.name = path.substr(path.find_last_of('/') + 1);
    packet.attributes(item);
    co_return item;
  }

  cardio::promise<void> rename_async(std::string source, std::string destination,
                                      cardio::cancellation stop) override {
    SftpPacket packet;
    packet.put(source);
    packet.put(destination);
    co_await request(SSH_FXP_RENAME, packet, SSH_FXP_STATUS, stop);
  }
  cardio::promise<void> remove_file_async(std::string path, cardio::cancellation stop) override {
    SftpPacket packet;
    packet.put(path);
    co_await request(SSH_FXP_REMOVE, packet, SSH_FXP_STATUS, stop);
  }
  cardio::promise<std::unique_ptr<RemoteFileReader>> open_read_async(
      std::string path, cardio::cancellation stop) override;
  cardio::promise<std::unique_ptr<RemoteFileWriter>> open_write_async(
      std::string path, std::uint64_t, std::optional<std::uint32_t>, cardio::cancellation stop) override;

  cardio::promise<std::string> read_link_async(std::string, cardio::cancellation) override {
    throw std::logic_error("SFTP symbolic links are unavailable");
  }
  cardio::promise<void> make_directory_async(std::string, std::optional<std::uint32_t>,
                                              cardio::cancellation) override {
    throw std::logic_error("SFTP directory creation is unavailable");
  }
  cardio::promise<void> remove_directory_async(std::string, cardio::cancellation) override {
    throw std::logic_error("SFTP directory removal is unavailable");
  }
  cardio::promise<void> make_symbolic_link_async(std::string, std::string, cardio::cancellation) override {
    throw std::logic_error("SFTP symbolic links are unavailable");
  }
  cardio::promise<void> set_attributes_async(std::string, RemoteFileAttributes,
                                              cardio::cancellation) override {
    throw std::logic_error("SFTP attribute modification is unavailable");
  }
};

class ChannelSftpClient::File final : public RemoteFileReader, public RemoteFileWriter {
  const std::shared_ptr<ChannelSftpClient> client;
  std::string handle;
  std::uint64_t position = 0;
  static constexpr std::size_t chunk = 32768;
public:
  File(std::shared_ptr<ChannelSftpClient> owner, std::string id)
      : client(std::move(owner)), handle(std::move(id)) {}

  RemoteFileCreationState creation_state() const noexcept override {
    return RemoteFileCreationState::created;
  }
  cardio::promise<std::size_t> read_async(std::span<std::byte> bytes,
                                          cardio::cancellation stop) override {
    SftpPacket packet;
    packet.put(handle);
    packet.offset(position);
    const auto requested = std::min(bytes.size(), chunk);
    if (!requested) co_return 0;
    packet.put(static_cast<std::uint32_t>(requested));
    if (!(co_await client->request(SSH_FXP_READ, packet, SSH_FXP_DATA, stop, SSH_FX_EOF)))
      co_return 0;
    const auto data = packet.text();
    if (data.empty() || data.size() > requested) throw RemoteFileError("Invalid SFTP data size", false);
    std::memcpy(bytes.data(), data.data(), data.size());
    position += data.size();
    co_return data.size();
  }

  cardio::promise<void> write_all_async(std::span<const std::byte> bytes,
                                        cardio::cancellation stop) override {
    while (!bytes.empty()) {
      const auto count = std::min(bytes.size(), chunk);
      SftpPacket packet;
      packet.put(handle);
      packet.offset(position);
      packet.put(std::string(reinterpret_cast<const char *>(bytes.data()), count));
      co_await client->request(SSH_FXP_WRITE, packet, SSH_FXP_STATUS, stop);
      bytes = bytes.subspan(count);
      position += count;
    }
  }

  cardio::promise<void> close_async(cardio::cancellation stop) override {
    if (!handle.empty()) co_await client->release(std::exchange(handle, {}), stop);
  }
};

cardio::promise<std::unique_ptr<RemoteFileReader>> ChannelSftpClient::open_read_async(
    std::string path, cardio::cancellation stop) {
  auto handle = co_await open(path, false, stop);
  co_return std::make_unique<File>(shared_from_this(), std::move(handle));
}

cardio::promise<std::unique_ptr<RemoteFileWriter>> ChannelSftpClient::open_write_async(
    std::string path, std::uint64_t, std::optional<std::uint32_t>, cardio::cancellation stop) {
  auto handle = co_await open(path, true, stop);
  co_return std::make_unique<File>(shared_from_this(), std::move(handle));
}

cardio::promise<std::shared_ptr<RemoteFileClient>>
open_win32_sftp(TerminalTransport stream, cardio::cancellation stop) {
  auto client = std::make_shared<ChannelSftpClient>(std::move(stream));
  co_await client->initialize(stop);
  co_return client;
}

}
