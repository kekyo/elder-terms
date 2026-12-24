// elder-terms: A terminal application, inspired by personal computing in the 1990s.
// Copyright (c) Kouji Matsui. (@kekyo@mi.kekyo.net)
// Under MIT.
// https://github.com/kekyo/elder-terms/

#include "curl-ftp-session.h"
#include "../tls/certificate-policy.h"

#ifdef _WIN32
#include <ws2tcpip.h>
#else
#include <arpa/inet.h>
#include <fcntl.h>
#include <sys/socket.h>
#include <sys/un.h>
#include <unistd.h>
#endif

#include <array>
#include <atomic>
#include <cerrno>
#include <condition_variable>
#include <cstring>
#include <deque>
#include <exception>
#include <mutex>
#include <set>
#include <stdexcept>
#include <system_error>
#include <utility>

namespace elder_terms {

struct CurlGlobal {
  CurlGlobal() {
    const CURLcode code = curl_global_init(CURL_GLOBAL_DEFAULT);
    if (code != CURLE_OK) {
      throw std::runtime_error(curl_easy_strerror(code));
    }
  }
  ~CurlGlobal() { curl_global_cleanup(); }
};

static void require_curl(CURLcode code) {
  if (code != CURLE_OK) {
    throw std::runtime_error(curl_easy_strerror(code));
  }
}

struct CurlOperation {
  CurlFtpRequest request;
  std::optional<TlsCertificateFailure> certificate_approval;
  cardio::cancellation cancellation;
  cardio::promise_source<CurlFtpResult> completion;
  std::exception_ptr callback_failure;
  std::array<char, CURL_ERROR_SIZE> error{};
  std::optional<long> response_before_quit;
  curl_slist *quote = nullptr;
  curl_slist *prequote = nullptr;

  ~CurlOperation() {
    curl_slist_free_all(quote);
    curl_slist_free_all(prequote);
  }
};

static curl_slist *make_commands(const std::vector<std::string> &commands) {
  curl_slist *result = nullptr;
  for (const auto &command : commands) {
    curl_slist *next = curl_slist_append(result, command.c_str());
    if (next == nullptr) {
      curl_slist_free_all(result);
      throw std::bad_alloc();
    }
    result = next;
  }
  return result;
}


static long curl_tls_version(FtpTlsVersion version, bool maximum) {
  switch (version) {
  case FtpTlsVersion::tls10: return maximum ? static_cast<long>(CURL_SSLVERSION_MAX_TLSv1_0) : static_cast<long>(CURL_SSLVERSION_TLSv1_0);
  case FtpTlsVersion::tls11: return maximum ? static_cast<long>(CURL_SSLVERSION_MAX_TLSv1_1) : static_cast<long>(CURL_SSLVERSION_TLSv1_1);
  case FtpTlsVersion::tls12: return maximum ? static_cast<long>(CURL_SSLVERSION_MAX_TLSv1_2) : static_cast<long>(CURL_SSLVERSION_TLSv1_2);
  case FtpTlsVersion::tls13: return maximum ? static_cast<long>(CURL_SSLVERSION_MAX_TLSv1_3) : static_cast<long>(CURL_SSLVERSION_TLSv1_3);
  }
  throw std::invalid_argument("Invalid FTPS TLS version");
}

// Network calls and callbacks belong to this worker. The caller only posts
// requests and wakes the condition variable; it never accesses an easy handle.
struct CurlWorker {
  FtpClientOpenOptions options;
  std::string proxy_socket_path;
  std::shared_ptr<TlsCertificatePolicy> certificates;
  std::mutex mutex;
  std::condition_variable changed;
  std::uint64_t revision = 0;
  std::deque<std::shared_ptr<CurlOperation>> pending;
  std::atomic_bool stopping = false;
  std::mutex socket_mutex;
  std::set<curl_socket_t> open_sockets;
  CURL *easy = nullptr;
  std::shared_ptr<CurlOperation> operation;
  cardio::promise_source<void> ready;

  CurlWorker(FtpClientOpenOptions options, std::string proxy_socket_path)
      : options(std::move(options)), proxy_socket_path(std::move(proxy_socket_path)) {
    if (this->options.connection.tls_mode != FtpTlsMode::none &&
        this->options.connection.certificate_error_action == FtpCertificateErrorAction::prompt)
      certificates = create_tls_certificate_policy(this->options.connection.address, this->options.connection.port,
          this->options.connection.tls_mode == FtpTlsMode::implicit_tls ? "ftps" : "ftp", 2);
  }

  void wake() {
    {
      const auto lock = std::lock_guard(mutex);
      ++revision;
    }
    changed.notify_all();
  }

  void request_stop() {
    stopping.store(true);
    wake();
  }

  void shutdown_sockets_locked() {
#ifdef _WIN32
    for (const auto fd : open_sockets) (void)::shutdown(fd, SD_BOTH);
#else
    for (const auto fd : open_sockets) (void)::shutdown(fd, SHUT_RDWR);
#endif
  }

  void shutdown_sockets() {
    const auto lock = std::lock_guard(socket_mutex);
    shutdown_sockets_locked();
  }

  void cancel(const std::shared_ptr<CurlOperation> &op) {
    wake();
    const auto lock = std::lock_guard(socket_mutex);
    // A cancellation callback can already be queued when its registration is
    // released. Never let a late callback interrupt a subsequent operation.
    if (operation == op) {
      shutdown_sockets_locked();
    }
  }

  static int close_socket(void *data, curl_socket_t fd) noexcept {
    auto *worker = static_cast<CurlWorker *>(data);
    const auto lock = std::lock_guard(worker->socket_mutex);
    worker->open_sockets.erase(fd);
#ifdef _WIN32
    return ::closesocket(fd) == 0 ? 0 : 1;
#else
    return ::close(fd) == 0 ? 0 : 1;
#endif
  }

#ifndef _WIN32
  static curl_socket_t open_proxy_socket(void *data, curlsocktype purpose,
                                       curl_sockaddr *) noexcept {
    const auto &worker = *static_cast<CurlWorker *>(data);
    if (purpose != CURLSOCKTYPE_IPCXN || worker.stopping.load()) return CURL_SOCKET_BAD;
    sockaddr_un address{};
    address.sun_family = AF_UNIX;
    if (worker.proxy_socket_path.empty() || worker.proxy_socket_path.size() >= sizeof(address.sun_path))
      return CURL_SOCKET_BAD;
    std::memcpy(address.sun_path, worker.proxy_socket_path.c_str(), worker.proxy_socket_path.size() + 1);
    const auto fd = ::socket(AF_UNIX, SOCK_STREAM | SOCK_CLOEXEC | SOCK_NONBLOCK, 0);
    if (fd < 0) return CURL_SOCKET_BAD;
    // A local nonblocking connect either completes immediately or fails. Never
    // wait on a full accept queue or substitute a TCP connection on failure.
    if (::connect(fd, reinterpret_cast<const sockaddr *>(&address), sizeof(address)) != 0) {
      ::close(fd);
      return CURL_SOCKET_BAD;
    }
    return fd;
  }
#endif

  static int configure_socket(void *data, curl_socket_t fd,
                                curlsocktype purpose) noexcept {
    auto *worker = static_cast<CurlWorker *>(data);
    try {
      if (check_accepted_socket(data, fd, purpose) != CURL_SOCKOPT_OK) {
        return CURL_SOCKOPT_ERROR;
      }
      const auto lock = std::lock_guard(worker->socket_mutex);
      if (worker->stopping.load() || (worker->operation &&
          worker->operation->cancellation.is_cancellation_requested())) {
        return CURL_SOCKOPT_ERROR;
      }
      // An accepted FTP socket is the active-mode data connection. Its TLS
      // handshake need not wait for the preliminary transfer response.
      if (worker->certificates && purpose == CURLSOCKTYPE_ACCEPT)
        worker->certificates->identity_slot = ftp_data_certificate_identity;
      worker->open_sockets.insert(fd);
      if (!worker->proxy_socket_path.empty()) return CURL_SOCKOPT_ALREADY_CONNECTED;
      return CURL_SOCKOPT_OK;
    } catch (...) {
      if (worker->operation) worker->operation->callback_failure = std::current_exception();
      return CURL_SOCKOPT_ERROR;
    }
  }

  void submit(std::shared_ptr<CurlOperation> op) {
    {
      const auto lock = std::lock_guard(mutex);
      if (stopping.load()) {
        op->completion.try_cancel();
        return;
      }
      pending.push_back(std::move(op));
    }
    changed.notify_all();
  }

  std::size_t exchange_bytes(char *bytes, std::size_t length, bool upload) {
    const auto op = operation;
    if (!op) return upload ? CURL_READFUNC_ABORT : CURL_WRITEFUNC_ERROR;
    const auto pause = upload ? CURL_READFUNC_PAUSE : CURL_WRITEFUNC_PAUSE;
    for (;;) {
      std::uint64_t observed;
      {
        const auto lock = std::lock_guard(mutex);
        observed = revision;
      }
      if (stopping.load() || op->cancellation.is_cancellation_requested()) {
        return upload ? CURL_READFUNC_ABORT : CURL_WRITEFUNC_ERROR;
      }
      std::size_t count;
      if (upload) {
        count = op->request.send
            ? op->request.send({reinterpret_cast<std::byte *>(bytes), length}) : 0;
      } else {
        count = op->request.receive
            ? op->request.receive({reinterpret_cast<const std::byte *>(bytes), length}) : length;
      }
      if (count != static_cast<std::size_t>(pause)) return count;
      // Retain the callback's buffer only while this callback is active.
      // Reading the revision before calling the consumer prevents lost wakes.
      auto lock = std::unique_lock(mutex);
      changed.wait(lock, [&] {
        return revision != observed || stopping.load() ||
            op->cancellation.is_cancellation_requested();
      });
    }
  }

  static std::size_t receive(char *bytes, std::size_t size, std::size_t count,
                              void *data) noexcept {
    auto *worker = static_cast<CurlWorker *>(data);
    try {
      return worker->exchange_bytes(bytes, size * count, false);
    } catch (...) {
      if (worker->operation) worker->operation->callback_failure = std::current_exception();
      return CURL_WRITEFUNC_ERROR;
    }
  }

  static std::size_t send(char *bytes, std::size_t size, std::size_t count,
                           void *data) noexcept {
    auto *worker = static_cast<CurlWorker *>(data);
    try {
      return worker->exchange_bytes(bytes, size * count, true);
    } catch (...) {
      if (worker->operation) worker->operation->callback_failure = std::current_exception();
      return CURL_READFUNC_ABORT;
    }
  }

  static int preserve_response_before_quit(
      CURL *handle, curl_infotype type, char *bytes, std::size_t size,
      void *data) noexcept {
    auto *worker = static_cast<CurlWorker *>(data);
    const auto op = worker->operation;
    if (!op || handle != worker->easy || type != CURLINFO_HEADER_OUT) return 0;
    try {
      if (std::string_view(bytes, size) == "QUIT\r\n") {
        // Before curl 8.5, evicting an older cached connection can replace
        // this transfer's final reply with that connection's QUIT response.
        // Keep the actual result before shutdown; never log callback contents.
        if (!op->response_before_quit) {
          long response = 0;
          require_curl(curl_easy_getinfo(handle, CURLINFO_RESPONSE_CODE, &response));
          op->response_before_quit = response;
        }
      } else {
        // An old connection may instead close before the next transfer starts.
        op->response_before_quit.reset();
      }
    } catch (...) {
      op->callback_failure = std::current_exception();
    }
    return 0;
  }

  static std::size_t header(char *bytes, std::size_t size, std::size_t count,
                             void *data) noexcept {
    auto *worker = static_cast<CurlWorker *>(data);
    const auto op = worker->operation;
    try {
      if (op && op->response_before_quit) return size * count;
      if (worker->certificates && size * count >= 4) {
        const std::string_view line(bytes, size * count);
        // Passive TLS may finish before curl reads 150/125. The successful
        // EPSV/PASV response precedes creation of that data connection.
        if (line.starts_with("227 ") || line.starts_with("229 ") ||
            line.starts_with("150 ") || line.starts_with("125 "))
          worker->certificates->identity_slot = ftp_data_certificate_identity;
      }
      if (op && op->request.header) op->request.header({bytes, size * count});
      return size * count;
    } catch (...) {
      op->callback_failure = std::current_exception();
      return CURL_WRITEFUNC_ERROR;
    }
  }

  static int progress(void *data, curl_off_t, curl_off_t,
                        curl_off_t, curl_off_t) noexcept {
    auto *worker = static_cast<CurlWorker *>(data);
    return worker->stopping.load() ||
        (worker->operation && worker->operation->cancellation.is_cancellation_requested());
  }

  static int check_accepted_socket(void *data, curl_socket_t fd,
                                    curlsocktype purpose) noexcept {
    if (purpose != CURLSOCKTYPE_ACCEPT) return CURL_SOCKOPT_OK;
    auto *worker = static_cast<CurlWorker *>(data);
    sockaddr_storage peer{};
    socklen_t length = sizeof(peer);
    char *primary = nullptr;
    if (::getpeername(fd, reinterpret_cast<sockaddr *>(&peer), &length) != 0 ||
        curl_easy_getinfo(worker->easy, CURLINFO_PRIMARY_IP, &primary) != CURLE_OK ||
        primary == nullptr) return CURL_SOCKOPT_ERROR;
    std::array<unsigned char, 16> expected{};
    if (::inet_pton(peer.ss_family, primary, expected.data()) != 1)
      return CURL_SOCKOPT_ERROR;
    const void *actual = peer.ss_family == AF_INET
        ? static_cast<const void *>(&reinterpret_cast<const sockaddr_in *>(&peer)->sin_addr)
        : static_cast<const void *>(&reinterpret_cast<const sockaddr_in6 *>(&peer)->sin6_addr);
    const std::size_t bytes = peer.ss_family == AF_INET ? 4 : 16;
    return std::memcmp(expected.data(), actual, bytes) == 0
        ? CURL_SOCKOPT_OK : CURL_SOCKOPT_ERROR;
  }


  void perform(const std::shared_ptr<CurlOperation> &op) noexcept {
    {
      const auto lock = std::lock_guard(socket_mutex);
      operation = op;
    }
    std::exception_ptr failure;
    CurlFtpResult result;
    try {
      op->cancellation.throw_if_cancellation_requested();
      if (easy == nullptr) {
        easy = curl_easy_init();
        if (!easy) throw std::bad_alloc();
      }
      if (certificates) {
        certificates->failure.reset();
        certificates->callback_failure = nullptr;
        certificates->identity_slot = ftp_control_certificate_identity;
        if (op->certificate_approval) approve_tls_certificate_failure(*certificates, *op->certificate_approval);
      }
      curl_easy_reset(easy);
      require_curl(curl_easy_setopt(easy, CURLOPT_URL, op->request.url.c_str()));
      require_curl(curl_easy_setopt(easy, CURLOPT_PROTOCOLS_STR, options.connection.tls_mode == FtpTlsMode::implicit_tls ? "ftps" : "ftp"));
      // FTP's secondary-connection resolver treats a Unix SOCKS URL as a DNS
      // hostname (e.g. curl 8.5 ftp_state_pasv_resp). Supply the private socket
      // through the public already-connected-socket API for both connections.
      // This numeric proxy address is only a resolver placeholder, never dialed.
      require_curl(curl_easy_setopt(easy, CURLOPT_PROXY,
          proxy_socket_path.empty() ? "" : "socks5h://127.0.0.1:1"));
#ifndef _WIN32
      if (!proxy_socket_path.empty()) {
        require_curl(curl_easy_setopt(easy, CURLOPT_OPENSOCKETFUNCTION, open_proxy_socket));
        require_curl(curl_easy_setopt(easy, CURLOPT_OPENSOCKETDATA, this));
      }
#endif
      require_curl(curl_easy_setopt(easy, CURLOPT_NOPROXY, ""));
      require_curl(curl_easy_setopt(easy, CURLOPT_NOSIGNAL, 1L));
      require_curl(curl_easy_setopt(easy, CURLOPT_USE_SSL, static_cast<long>(options.connection.tls_mode == FtpTlsMode::none ? CURLUSESSL_NONE : CURLUSESSL_ALL)));
      if (options.connection.tls_mode != FtpTlsMode::none) {
        if (curl_version_info(CURLVERSION_NOW)->version_num < 0x080500) {
          require_curl(curl_easy_setopt(easy, CURLOPT_DEBUGFUNCTION, preserve_response_before_quit));
          require_curl(curl_easy_setopt(easy, CURLOPT_DEBUGDATA, this));
          require_curl(curl_easy_setopt(easy, CURLOPT_VERBOSE, 1L));
        }
        const bool legacy_tls13_shutdown =
            curl_version_info(CURLVERSION_NOW)->version_num < 0x080900 &&
            (!options.connection.tls_max_version ||
             *options.connection.tls_max_version == FtpTlsVersion::tls13);
        if (legacy_tls13_shutdown) {
          // Before curl 8.9, upload shutdown can also discard TLS 1.3 tickets,
          // leaving a cached session that cannot resume the next data connection.
          require_curl(curl_easy_setopt(easy, CURLOPT_FRESH_CONNECT, 1L));
        }
        require_curl(curl_easy_setopt(easy, CURLOPT_SSL_VERIFYPEER, 1L));
        require_curl(curl_easy_setopt(easy, CURLOPT_SSL_VERIFYHOST, certificates ? 0L : 2L));
        require_curl(curl_easy_setopt(easy, CURLOPT_SSLVERSION, (curl_tls_version(options.connection.tls_min_version, false) |
            (options.connection.tls_max_version ? curl_tls_version(*options.connection.tls_max_version, true) : 0L))));
        require_curl(curl_easy_setopt(easy, CURLOPT_FTPSSLAUTH, static_cast<long>(options.connection.tls_auth_order == FtpTlsAuthOrder::ssl ? CURLFTPAUTH_SSL :
            options.connection.tls_auth_order == FtpTlsAuthOrder::automatic ? CURLFTPAUTH_DEFAULT : CURLFTPAUTH_TLS)));
        if (certificates) {
          // The callback replaces hostname checking and retains peer checking.
          // This worker and its connection cache never change endpoint/policy.
          require_curl(curl_easy_setopt(easy, CURLOPT_SSL_CTX_FUNCTION, configure_tls_certificate_context));
          require_curl(curl_easy_setopt(easy, CURLOPT_SSL_CTX_DATA, certificates.get()));
        }
        auto ciphers = options.connection.tls_cipher_list;
        if (options.connection.tls_compatibility == FtpTlsCompatibility::openssl_legacy && ciphers.empty()) ciphers = "DEFAULT";
        if (!ciphers.empty()) {
          ciphers += ":!aNULL:!eNULL";
          if (options.connection.tls_compatibility == FtpTlsCompatibility::openssl_legacy) ciphers += ":@SECLEVEL=0";
          require_curl(curl_easy_setopt(easy, CURLOPT_SSL_CIPHER_LIST, ciphers.c_str()));
        }
        if (!options.connection.tls13_cipher_list.empty())
          require_curl(curl_easy_setopt(easy, CURLOPT_TLS13_CIPHERS, options.connection.tls13_cipher_list.c_str()));
        require_curl(configure_tls_trust(easy, options.connection.ca_file));
      }
      require_curl(curl_easy_setopt(easy, CURLOPT_USERNAME, options.connection.username.c_str()));
      require_curl(curl_easy_setopt(easy, CURLOPT_PASSWORD, options.password.c_str()));
      // RFC 2577 describes PASV address substitution attacks. The control peer
      // is authoritative; only the advertised port is used.
      require_curl(curl_easy_setopt(easy, CURLOPT_FTP_SKIP_PASV_IP, 1L));
      require_curl(curl_easy_setopt(easy, CURLOPT_FTP_USE_EPSV, 1L));
      require_curl(curl_easy_setopt(easy, CURLOPT_FTP_USE_EPRT, 1L));
      require_curl(curl_easy_setopt(easy, CURLOPT_FTPPORT,
          options.connection.data_connection_mode == FtpDataConnectionMode::active ? "-" : nullptr));
      require_curl(curl_easy_setopt(easy, CURLOPT_FTP_FILEMETHOD, static_cast<long>(CURLFTPMETHOD_SINGLECWD)));
      require_curl(curl_easy_setopt(easy, CURLOPT_PATH_AS_IS, 1L));
      require_curl(curl_easy_setopt(easy, CURLOPT_TRANSFERTEXT, 0L));
      require_curl(curl_easy_setopt(easy, CURLOPT_CONNECTTIMEOUT, 30L));
      require_curl(curl_easy_setopt(easy, CURLOPT_SERVER_RESPONSE_TIMEOUT, 30L));
      require_curl(curl_easy_setopt(easy, CURLOPT_ACCEPTTIMEOUT_MS, 30000L));
      require_curl(curl_easy_setopt(easy, CURLOPT_UPLOAD, op->request.upload ? 1L : 0L));
      require_curl(curl_easy_setopt(easy, CURLOPT_NOBODY, op->request.no_body ? 1L : 0L));
      require_curl(curl_easy_setopt(easy, CURLOPT_CUSTOMREQUEST,
          op->request.custom_request.empty() ? nullptr : op->request.custom_request.c_str()));
      op->quote = make_commands(op->request.quote);
      op->prequote = make_commands(op->request.prequote);
      require_curl(curl_easy_setopt(easy, CURLOPT_QUOTE, op->quote));
      require_curl(curl_easy_setopt(easy, CURLOPT_PREQUOTE, op->prequote));
      require_curl(curl_easy_setopt(easy, CURLOPT_WRITEFUNCTION, receive));
      require_curl(curl_easy_setopt(easy, CURLOPT_WRITEDATA, this));
      require_curl(curl_easy_setopt(easy, CURLOPT_READFUNCTION, send));
      require_curl(curl_easy_setopt(easy, CURLOPT_READDATA, this));
      require_curl(curl_easy_setopt(easy, CURLOPT_HEADERFUNCTION, header));
      require_curl(curl_easy_setopt(easy, CURLOPT_HEADERDATA, this));
      require_curl(curl_easy_setopt(easy, CURLOPT_XFERINFOFUNCTION, progress));
      require_curl(curl_easy_setopt(easy, CURLOPT_XFERINFODATA, this));
      require_curl(curl_easy_setopt(easy, CURLOPT_NOPROGRESS, 0L));
      require_curl(curl_easy_setopt(easy, CURLOPT_SOCKOPTFUNCTION, configure_socket));
      require_curl(curl_easy_setopt(easy, CURLOPT_SOCKOPTDATA, this));
      require_curl(curl_easy_setopt(easy, CURLOPT_ERRORBUFFER, op->error.data()));
      require_curl(curl_easy_setopt(easy, CURLOPT_CLOSESOCKETFUNCTION, close_socket));
      require_curl(curl_easy_setopt(easy, CURLOPT_CLOSESOCKETDATA, this));
      require_curl(curl_easy_setopt(easy, CURLOPT_MAXCONNECTS, 1L));
      result.code = curl_easy_perform(easy);
      result.error = op->error.data();
      if (certificates) {
        result.certificate_failure = certificates->failure;
        if (certificates->callback_failure) op->callback_failure = certificates->callback_failure;
      }
      require_curl(curl_easy_getinfo(easy, CURLINFO_RESPONSE_CODE, &result.response_code));
      if (op->response_before_quit) result.response_code = *op->response_before_quit;
      char *entry = nullptr;
      require_curl(curl_easy_getinfo(easy, CURLINFO_FTP_ENTRY_PATH, &entry));
      if (entry != nullptr) result.entry_path = entry;
    } catch (...) {
      failure = std::current_exception();
    }
    // Cleanup may still invoke callbacks. Only worker-owned user data remains
    // installed after the request's command lists and error buffer are released.
    if (easy) {
      curl_easy_setopt(easy, CURLOPT_QUOTE, nullptr);
      curl_easy_setopt(easy, CURLOPT_PREQUOTE, nullptr);
      curl_easy_setopt(easy, CURLOPT_ERRORBUFFER, nullptr);
      if (result.certificate_failure ||
          options.connection.data_connection_mode == FtpDataConnectionMode::active) {
        // Close Active transports after copying the response and login path,
        // before the next operation opens a connection. Reuse can complete a
        // download before accepting data; overlapping connections can block a
        // single-connection server. Failed certificates also need a new
        // transport, preserving only this logical session's exact approvals.
        // A failed mutation is never replayed here.
        curl_easy_cleanup(easy);
        easy = nullptr;
      }
    }
    {
      const auto lock = std::lock_guard(socket_mutex);
      operation.reset();
    }
    if (stopping.load() || op->cancellation.is_cancellation_requested()) {
      op->completion.try_cancel();
    } else if (failure || op->callback_failure) {
      op->completion.try_reject(failure ? failure : op->callback_failure);
    } else {
      op->completion.try_resolve(std::move(result));
    }
  }

  void run() noexcept {
    try {
      easy = curl_easy_init();
      if (easy == nullptr) throw std::bad_alloc();
      ready.try_resolve();
      for (;;) {
        std::shared_ptr<CurlOperation> next;
        {
          auto lock = std::unique_lock(mutex);
          changed.wait(lock, [&] { return stopping.load() || !pending.empty(); });
          if (stopping.load()) break;
          next = std::move(pending.front());
          pending.pop_front();
        }
        perform(next);
      }
    } catch (...) {
      ready.try_reject(std::current_exception());
    }
    stopping.store(true);
    std::deque<std::shared_ptr<CurlOperation>> remaining;
    {
      const auto lock = std::lock_guard(mutex);
      remaining.swap(pending);
    }
    for (const auto &op : remaining) op->completion.try_cancel();
    if (easy != nullptr) curl_easy_cleanup(easy);
    easy = nullptr;
  }
};

// start_new reports thread-start failures through its returned promise. Also
// settle initialization in that case, so the factory cannot wait indefinitely.
static cardio::promise<void> observe_worker_async(
    std::shared_ptr<CurlWorker> worker, cardio::promise<void> task) {
  try {
    co_await task;
  } catch (...) {
    worker->ready.try_reject(std::current_exception());
    throw;
  }
}


// The cached connection's QUIT uses an internal curl handle without our
// progress callback. Bound graceful shutdown with a caller-owned timer. Only
// socket shutdown crosses threads; curl performs close and cleanup itself.
static cardio::promise<void> bound_shutdown_async(
    std::shared_ptr<CurlWorker> worker, cardio::cancellation cancellation) {
  try {
    co_await cardio::promises::delay(1000, cancellation);
    worker->shutdown_sockets();
  } catch (const cardio::canceled_exception &) {
  }
}

#ifdef _WIN32
struct CurlExitSignal {
  cardio::promise_source<void> finished;
  ~CurlExitSignal() { (void)finished.try_resolve(); }
};
#else
struct CurlOwnedDescriptor {
  int fd = -1;

  CurlOwnedDescriptor() = default;
  explicit CurlOwnedDescriptor(int fd) : fd(fd) {}
  CurlOwnedDescriptor(CurlOwnedDescriptor &&other) noexcept
      : fd(std::exchange(other.fd, -1)) {}
  CurlOwnedDescriptor(const CurlOwnedDescriptor &) = delete;
  CurlOwnedDescriptor &operator=(const CurlOwnedDescriptor &) = delete;
  ~CurlOwnedDescriptor() { reset(); }

  void reset() noexcept {
    if (fd >= 0) (void)::close(std::exchange(fd, -1));
  }
};
#endif

class CurlFtpSessionAdapter final : public CurlFtpSession {
  std::shared_ptr<CurlWorker> worker;
  std::shared_ptr<SshSocksProxy> proxy;
#ifdef _WIN32
  cardio::promise<void> thread_exit;
#else
  CurlOwnedDescriptor thread_exit_read;
#endif
  cardio::promise<void> worker_task;
  cardio::primitives::mutex stop_mutex;
  bool stopped = false;
  cardio::cancellation_source confirmation_stop;
  std::optional<TlsCertificateFailure> pending_approval;

public:
  CurlFtpSessionAdapter(std::shared_ptr<CurlWorker> worker, std::shared_ptr<SshSocksProxy> proxy)
      : worker(std::move(worker)), proxy(std::move(proxy)) {
#ifdef _WIN32
    auto exit_writer = std::make_unique<CurlExitSignal>();
    thread_exit = exit_writer->finished.get_promise();
#else
    int descriptors[2];
    if (::pipe2(descriptors, O_CLOEXEC | O_NONBLOCK) != 0) {
      throw std::system_error(errno, std::generic_category(), "FTP worker exit pipe");
    }
    thread_exit_read.fd = descriptors[0];
    auto exit_writer = CurlOwnedDescriptor(descriptors[1]);
#endif
    worker_task = observe_worker_async(this->worker,
        cardio::promises::start_new(
            [state = this->worker,
             exit_writer = std::move(exit_writer)]() mutable {
              // start_new resolves before destroying its local dispatcher.
              // Thread-local destruction signals exit only after teardown.
              thread_local auto exit_signal = std::move(exit_writer);
              (void)exit_signal;
              state->run();
            }));
  }

  ~CurlFtpSessionAdapter() override {
    (void)confirmation_stop.cancel();
    worker->request_stop();
    worker->shutdown_sockets();
  }

  cardio::promise<CurlFtpResult> perform_async(
      CurlFtpRequest request, cardio::cancellation cancellation) override {
    auto combined = cardio::cancellations::any(cancellation, confirmation_stop.get_cancellation());
    cancellation = combined.get_cancellation();
    for (;;) {
      cancellation.throw_if_cancellation_requested();
      auto op = std::make_shared<CurlOperation>();
      op->request = request;
      op->certificate_approval = std::exchange(pending_approval, std::nullopt);
      op->cancellation = cancellation;
      auto completed = op->completion.get_promise();
      auto registration = cancellation.on_cancellation_requested(
          [state = worker, op] { state->cancel(op); });
      worker->submit(op);
      auto result = co_await completed;
      if (!result.certificate_failure || !worker->options.confirm_certificate) co_return result;
      const auto accepted = co_await worker->options.confirm_certificate(*result.certificate_failure, cancellation);
      cancellation.throw_if_cancellation_requested();
      if (!accepted) co_return result;
      pending_approval = result.certificate_failure;
      if (request.initial_authentication && result.certificate_failure->identity_slot == ftp_control_certificate_identity) continue;
      result.certificate_accepted = true;
      result.error += "; certificate accepted for this connection; the failed operation was not retried";
      co_return result;
    }
  }

  void resume() override { worker->wake(); }

  cardio::promise<void> stop_async() override {
    (void)confirmation_stop.cancel();
    worker->request_stop();
    auto lock = std::move(co_await stop_mutex.lock());
    if (!stopped) {
      cardio::cancellation_source timer_cancel;
      auto deadline = bound_shutdown_async(worker, timer_cancel.get_cancellation());
      std::exception_ptr failure;
      try {
        co_await worker_task;
      } catch (...) {
        failure = std::current_exception();
      }
#ifdef _WIN32
      co_await thread_exit;
#else
      // No bytes are written: hangup signals worker dispatcher teardown.
      // A failed thread start also closes the callable's owned writer.
      co_await cardio::from_fd(thread_exit_read.fd, cardio::fd_event::read);
      thread_exit_read.reset();
#endif
      (void)timer_cancel.cancel();
      co_await deadline;
#ifndef _WIN32
      co_await stop_ssh_socks_proxy_async(proxy);
#endif
      stopped = true;
      if (failure) std::rethrow_exception(failure);
    }
  }
};

cardio::promise<std::shared_ptr<CurlFtpSession>>
open_curl_ftp_session_async(FtpClientOpenOptions options) {
  if (!options.connection.validation_errors.empty())
    throw std::invalid_argument(options.connection.validation_errors.front());
  if (options.proxy && options.connection.data_connection_mode == FtpDataConnectionMode::active)
    throw std::invalid_argument("SSH proxy requires passive FTP/FTPS; select Passive or disable SSH proxy");
  static const CurlGlobal global;
  (void)global;
  const curl_version_info_data *version = curl_version_info(CURLVERSION_NOW);
  if (version->version_num < 0x075801 || version->age < CURLVERSION_ELEVENTH) {
    throw std::runtime_error("FTP requires libcurl 7.88.1 or newer");
  }
  // curl 7.87/7.88 omitted the TLS filter for active FTP data sockets.
  // The public API cannot repair that connection; reject before authentication.
  if (options.connection.tls_mode != FtpTlsMode::none &&
      options.connection.data_connection_mode == FtpDataConnectionMode::active &&
      version->version_num < 0x080000)
    throw std::runtime_error("Active FTPS requires libcurl 8.0.0 or newer; select Passive or update libcurl");
  bool asynchronous_dns = false;
  bool ssl = false;
  for (const char *const *feature = version->feature_names; feature && *feature; ++feature) {
    ssl = ssl || std::string_view(*feature) == "SSL";
    asynchronous_dns = asynchronous_dns || std::string_view(*feature) == "AsynchDNS";
  }
  if (!asynchronous_dns) {
    throw std::runtime_error("FTP requires libcurl with asynchronous DNS");
  }
  if (options.connection.tls_mode != FtpTlsMode::none && !ssl)
    throw std::runtime_error("FTPS requires libcurl with TLS support");
  bool ftp = false;
  bool ftps = false;
  for (const char *const *protocol = version->protocols; *protocol; ++protocol) {
    ftps = ftps || std::string_view(*protocol) == "ftps";
    ftp = ftp || std::string_view(*protocol) == "ftp";
  }
  if (!ftp) throw std::runtime_error("libcurl was built without FTP support");
  if (options.connection.tls_mode == FtpTlsMode::implicit_tls && !ftps)
    throw std::runtime_error("libcurl was built without FTPS support");
  if (options.connection.tls_mode != FtpTlsMode::none &&
      (options.connection.tls_compatibility == FtpTlsCompatibility::openssl_legacy ||
       !options.connection.tls_cipher_list.empty() || !options.connection.tls13_cipher_list.empty()) &&
      (!version->ssl_version || !std::string_view(version->ssl_version).starts_with("OpenSSL/")))
    throw std::runtime_error("These FTPS cipher and compatibility settings require OpenSSL");
  // SSH forwarding belongs to the caller's dispatcher. The worker receives
  // only the socket path and must not release the last gateway owner.
  auto proxy = std::exchange(options.proxy, nullptr);
#ifdef _WIN32
  if (proxy) throw std::invalid_argument("FTP via SSH is unavailable on Windows");
  auto worker = std::make_shared<CurlWorker>(std::move(options), std::string{});
#else
  auto worker = std::make_shared<CurlWorker>(std::move(options), ssh_socks_proxy_socket_path(proxy));
#endif
  auto ready = worker->ready.get_promise();
  auto session = std::make_shared<CurlFtpSessionAdapter>(worker, std::move(proxy));
  std::exception_ptr failure;
  try {
    co_await ready;
  } catch (...) {
    failure = std::current_exception();
  }
  if (failure) {
    co_await session->stop_async();
    std::rethrow_exception(failure);
  }
  co_return session;
}

} // namespace elder_terms
