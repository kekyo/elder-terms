// elder-terms: A terminal application, inspired by personal computing in the 1990s.
// Copyright (c) Kouji Matsui. (@kekyo@mi.kekyo.net)
// Under MIT.
// https://github.com/kekyo/elder-terms/

#include "wx-file-profile.h"
#include "wx-transfer-window.h"
#include "../ftp/ftp-client.h"
#include "../http/http-client.h"
#include "../smb/smb-client.h"
#include "../nfs/nfs-options.h"
#include "../webdav/webdav-client.h"

#include <elder-terms/settings/general-settings.h>
#include <elder-terms/settings/http-settings.h>
#include <elder-terms/settings/settings-store-io.h>
#include <elder-terms/settings/ssh-proxy-settings.h>
#include <memory>
#include <wx/app.h>
#include <wx/msgdlg.h>
#include <wx/textdlg.h>

namespace elder_terms {

struct FileDispatcher {
#ifdef _WIN32
  cardio::dispatcher_group group;
  cardio::dispatcher_host_win32_auto dispatcher{group};
#else
  cardio::dispatcher_group_glib group;
  cardio::dispatcher_host_glib_auto dispatcher{group};
#endif
  ~FileDispatcher() { group.shutdown(); }
};

static cardio::promise<bool> confirm_certificate(const TlsCertificateFailure &failure,
                                                  cardio::cancellation stop) {
  stop.throw_if_cancellation_requested();
  const auto endpoint = failure.address + ":" + std::to_string(failure.port);
  const auto summary = wxString::FromUTF8(endpoint + "\n" + failure.reason + "\n\n") +
      _("Subject: ") + wxString::FromUTF8(failure.subject) + "\n" +
      _("Issuer: ") + wxString::FromUTF8(failure.issuer) + "\n" +
      _("Valid from: ") + wxString::FromUTF8(failure.not_before) + "\n" +
      _("Valid until: ") + wxString::FromUTF8(failure.not_after) + "\n" +
      _("SHA-256: ") + wxString::FromUTF8(failure.sha256) + "\n\n" +
      _("Accept this certificate error for this session only?");
  wxMessageDialog prompt(wxTheApp->GetTopWindow(), summary, _("Certificate verification"),
                         wxYES_NO | wxNO_DEFAULT | wxICON_WARNING);
  prompt.SetYesNoLabels(_("&Accept"), _("&Reject"));
  const auto answer = prompt.ShowModal();
  stop.throw_if_cancellation_requested();
  co_return answer == wxID_YES;
}

static std::string request_password(const wxString &caption, std::string &username,
                                    const std::string &address, cardio::cancellation stop) {
  if (username.empty()) username = g_get_user_name();
  wxPasswordEntryDialog dialog(wxTheApp->GetTopWindow(),
      wxString::FromUTF8(username + "@" + address), caption);
  if (dialog.ShowModal() != wxID_OK) throw std::runtime_error("Login canceled");
  stop.throw_if_cancellation_requested();
  return dialog.GetValue().utf8_string();
}

static cardio::promise<std::shared_ptr<RemoteFileClient>> connect_ftp(
    FtpConnectionSettings settings, cardio::cancellation stop) {
  stop.throw_if_cancellation_requested();
  FtpClientOpenOptions options;
  options.password = request_password(_("FTP password"), settings.username, settings.address, stop);
  options.connection = std::move(settings);
  options.confirm_certificate = confirm_certificate;
  co_return co_await open_ftp_client_async(std::move(options), stop);
}

static cardio::promise<std::shared_ptr<RemoteFileClient>> connect_http(
    HttpConnectionSettings settings, cardio::cancellation stop) {
  stop.throw_if_cancellation_requested();
  if (settings.base_url.empty()) throw std::invalid_argument("HTTP base URL is required");
  HttpClientOpenOptions options;
  if (settings.authentication != HttpAuthentication::none)
    options.password = request_password(_("HTTP password"), settings.username, settings.address, stop);
  options.transport = {.scheme = settings.scheme, .address = settings.address, .port = settings.port,
      .authentication = settings.authentication, .username = settings.username, .ca_file = settings.ca_file,
      .prompt_certificate = settings.prompt_certificate, .connect_timeout_seconds = settings.connect_timeout_seconds,
      .idle_timeout_seconds = settings.idle_timeout_seconds, .validation_errors = settings.validation_errors};
  options.base_url = settings.base_url;
  options.start_url = settings.start_url;
  options.confirm_certificate = confirm_certificate;
  co_return co_await open_http_client_async(std::move(options), stop);
}

static cardio::promise<std::shared_ptr<RemoteFileClient>> connect_webdav(
    WebdavConnectionSettings settings, cardio::cancellation stop) {
  stop.throw_if_cancellation_requested();
  WebdavClientOpenOptions options;
  if (settings.authentication != WebdavAuthentication::none)
    options.password = request_password(_("WebDAV password"), settings.username, settings.address, stop);
  options.connection = std::move(settings);
  options.confirm_certificate = confirm_certificate;
  co_return co_await open_webdav_client_async(std::move(options), stop);
}

static cardio::promise<std::shared_ptr<RemoteFileClient>> connect_smb(
    SmbConnectionSettings settings, cardio::cancellation stop) {
  stop.throw_if_cancellation_requested();
  if (settings.address.empty()) throw std::invalid_argument("SMB server address is required");
  if (!settings.validation_errors.empty()) throw std::invalid_argument(settings.validation_errors.front());
  SmbClientOpenOptions options;
  options.password = request_password(_("SMB password"), settings.username, settings.address, stop);
  options.connection = std::move(settings);
  co_return co_await open_smb_server_async(std::move(options), stop);
}

static cardio::promise<std::shared_ptr<RemoteFileClient>> invalid_profile(const std::string &message) {
  throw std::invalid_argument(message);
}

bool open_wx_file_profile(const std::filesystem::path &path, const std::filesystem::path &defaults,
                          const SettingsStore *draft, std::function<void()> closed) {
  std::vector<std::string> errors;
  SettingsStore saved;
  std::string type;
  if (draft) {
    type = setting_string_value_or_default(*draft, general_type_setting_key(), "");
  } else {
    const auto utf8 = path.u8string();
    const std::string filename(utf8.begin(), utf8.end());
    std::unique_ptr<GKeyFile, decltype(&g_key_file_unref)> file(g_key_file_new(), g_key_file_unref);
    if (!g_key_file_load_from_file(file.get(), filename.c_str(), G_KEY_FILE_NONE, nullptr)) return false;
    std::unique_ptr<gchar, decltype(&g_free)> kind(
        g_key_file_get_string(file.get(), "general", "type", nullptr), g_free);
    if (kind) type = kind.get();
    if (type != "ftp" && type != "http" && type != "webdav" && type != "smb" && type != "nfs") return false;
    auto definitions = type == "http" ? http_connection_setting_definitions() :
        type == "nfs" ? nfs_connection_setting_definitions() :
        type == "smb" ? smb_connection_setting_definitions() :
        type == "webdav" ? webdav_connection_setting_definitions() : ftp_connection_setting_definitions();
    const auto proxy = ssh_proxy_setting_definitions();
    definitions.insert(definitions.end(), proxy.begin(), proxy.end());
    saved = create_inherited_settings_store(definitions, defaults);
    load_settings_store_from_key_file(&saved, file.get(), &errors);
  }
  if (type != "ftp" && type != "http" && type != "webdav" && type != "smb" && type != "nfs") return false;
  const auto &store = draft ? *draft : saved;
  const auto gateway = ssh_proxy_settings(store);
  if (gateway.enabled || !gateway.validation_errors.empty())
    errors.emplace_back("This file service requires a direct connection. SSH proxy is configured.");

  TransferWindowOptions options;
  std::string service;
  OpenFileService open;
  if (type == "http") {
    auto settings = http_connection_settings(store);
    service = settings.scheme == "https" ? "HTTPS" : "HTTP";
    options.local_directory = settings.local_directory;
    options.remote_directory = settings.start_url;
    options.stop = stop_http_client_async;
    open = [settings](cardio::cancellation stop) { return connect_http(settings, stop); };
  } else if (type == "webdav") {
    auto settings = webdav_connection_settings(store);
    service = "WebDAV";
    options.local_directory = settings.local_directory;
    options.remote_directory = settings.remote_directory;
    options.stop = stop_webdav_client_async;
    open = [settings](cardio::cancellation stop) { return connect_webdav(settings, stop); };
  } else if (type == "nfs") {
    auto settings = nfs_connection_settings(store);
    service = "NFS";
    options.local_directory = settings.local_directory;
    options.remote_directory = settings.version == "4.0" ? settings.namespace_path : settings.export_path;
    if (options.remote_directory.empty()) options.remote_directory = "/";
    options.stop = stop_nfs_client_async;
    open = [settings](cardio::cancellation stop) {
      return open_nfs_server_async(nfs_open_options(settings), stop);
    };
  } else if (type == "smb") {
    auto settings = smb_connection_settings(store);
    service = "SMB";
    options.local_directory = settings.local_directory;
    options.remote_directory = settings.remote_directory;
    options.stop = stop_smb_client_async;
    open = [settings](cardio::cancellation stop) { return connect_smb(settings, stop); };
  } else {
    append_ftp_connection_warnings(store, &errors);
    auto settings = ftp_connection_settings(store);
    service = settings.tls_mode == FtpTlsMode::none ? "FTP" : "FTPS";
    options.local_directory = settings.local_directory;
    options.remote_directory = settings.remote_directory;
    options.stop = stop_ftp_client_async;
    open = [settings](cardio::cancellation stop) { return connect_ftp(settings, stop); };
  }
  if (!errors.empty()) {
    open = [message = errors.front()](cardio::cancellation) { return invalid_profile(message); };
  }
  // Keep the dispatcher until the wx frame and its completed promises are released.
  options.closed = [runtime = std::make_shared<FileDispatcher>(), done = std::move(closed)] {
    wxTheApp->CallAfter(done);
  };
  WxTransferWindow *window = nullptr;
  show_transfer_window(window, service, std::move(open), std::move(options));
  return true;
}

}
