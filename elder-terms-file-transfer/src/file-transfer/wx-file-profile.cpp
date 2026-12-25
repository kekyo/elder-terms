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
#include <wx/button.h>
#include <wx/sizer.h>
#include <wx/stattext.h>
#include <wx/textctrl.h>
#include "../../../elder-terms-terminal/src/wx/terminal-dispatcher.h"
#ifdef __WXGTK__
#include "../nfs/nfs-ssh-proxy.h"
#include "../sftp/sftp-client.h"
#include "file-transfer-paths.h"
#include "../../../shared/src/connection-runtime/ssh/ssh-socks-proxy.h"
#include <elder-terms/settings.h>
#endif

namespace elder_terms {

#ifdef __WXGTK__
static cardio::promise<SshUserPromptResponse> ask_file_ssh(
    const SshUserPrompt &prompt, cardio::cancellation stop) {
  stop.throw_if_cancellation_requested();
  const auto title = wxString::FromUTF8(prompt.title.empty() ? "SSH" : prompt.title);
  auto message = wxString::FromUTF8(prompt.message);
  if (!prompt.monospace_message.empty()) message += "\n\n" + wxString::FromUTF8(prompt.monospace_message);
  SshUserPromptResponse response;
  if (prompt.input_required && prompt.accept_visible) {
    wxTextEntryDialog dialog(wxTheApp->GetTopWindow(), message, title, wxString::FromUTF8(prompt.initial_text),
                             wxOK | wxCANCEL | (prompt.echo ? 0 : wxTE_PASSWORD));
    response.accepted = dialog.ShowModal() == wxID_OK;
    if (response.accepted) response.text = dialog.GetValue().utf8_string();
  } else if (prompt.accept_visible || prompt.host_key_reset_available) {
    wxMessageDialog dialog(wxTheApp->GetTopWindow(), message, title, wxYES_NO | wxNO_DEFAULT | wxICON_WARNING);
    dialog.SetYesNoLabels(prompt.host_key_reset_available ? _("Reset and Connect") : _("Accept"), _("Cancel"));
    if (dialog.ShowModal() == wxID_YES) {
      response.reset_host_key = prompt.host_key_reset_available;
      response.accepted = !response.reset_host_key;
    }
  } else {
    wxMessageBox(message, title, wxOK | wxICON_ERROR, wxTheApp->GetTopWindow());
  }
  stop.throw_if_cancellation_requested();
  co_return response;
}

static TerminalSessionCallbacks file_ssh_callbacks() {
  TerminalSessionCallbacks callbacks;
  callbacks.ssh_prompt = ask_file_ssh;
  return callbacks;
}
#endif

// The file client must release every channel before the gateway is stopped.
// Keep both in the same dispatcher, including when the launcher stays open.
struct FileRoute {
#ifdef __WXGTK__
  std::shared_ptr<AuthenticatedSshTransport> shared;
  std::weak_ptr<AuthenticatedSshTransport> active;
  SshProxySettings gateway;
  std::string known_hosts;
  std::shared_ptr<SshSocksProxy> socks;
  std::shared_ptr<SshTcpProxy> tcp;

  cardio::promise<void> connect_socks(const std::string &address, cardio::cancellation stop) {
    socks = co_await open_ssh_socks_proxy_async(gateway, address, file_ssh_callbacks(),
        {.known_hosts_file = known_hosts, .config_file = {}}, stop);
  }

  cardio::promise<void> connect_tcp(cardio::cancellation stop) {
    tcp = co_await open_ssh_tcp_proxy_async(gateway, file_ssh_callbacks(),
        {.known_hosts_file = known_hosts, .config_file = {}}, stop);
  }

  cardio::promise<void> close() {
    if (socks) co_await stop_ssh_socks_proxy_async(std::exchange(socks, {}));
    if (tcp) co_await stop_ssh_tcp_proxy_async(std::exchange(tcp, {}));
  }
#endif
};

#ifdef __WXGTK__
static cardio::promise<std::shared_ptr<RemoteFileClient>> connect_sftp(
    SftpConnectionSettings settings, FileRoute &route, cardio::cancellation stop) {
  if (route.shared && co_await route.shared->is_connected_async(stop)) {
    route.active = route.shared;
    co_return co_await open_exclusive_sftp_client_async(route.shared, stop);
  }
  route.shared.reset();
  const auto callbacks = file_ssh_callbacks();
  AuthenticatedSshTransportOptions options{route.known_hosts, {}, route.gateway};
  auto transport = co_await AuthenticatedSshTransport::connect_async(settings.endpoint, callbacks, options, stop);
  route.active = transport;
  co_return co_await open_exclusive_sftp_client_async(std::move(transport), stop);
}

void show_wx_shell_sftp(const std::shared_ptr<WxTransferWindow *> &slot, const std::filesystem::path &path,
                        const SettingsStore &store,
                        const std::string &known_hosts, std::shared_ptr<AuthenticatedSshTransport> transport) {
  auto route = std::make_shared<FileRoute>();
  route->shared = std::move(transport);
  route->gateway = ssh_proxy_connection_settings(store);
  route->known_hosts = known_hosts;
  const auto sftp = sftp_connection_settings(store);
  TransferWindowOptions options;
  options.profile = std::make_shared<WxFileProfile>(path, std::make_shared<SettingsStore>(store), known_hosts);
  options.hash_transport = [route] { return route->active.lock(); };
  options.local_directory = resolve_file_transfer_local_directory(store, sftp.local_directory);
  options.remote_directory = sftp.remote_directory;
  // No callback may refer to the terminal host. It can disappear during an upload.
  options.closed = [slot, loop = terminal_dispatcher()] { *slot = nullptr; };
  show_transfer_window(*slot, "SFTP", [route, sftp](cardio::cancellation stop) {
    return connect_sftp(sftp, *route, stop);
  }, std::move(options));
}

static cardio::promise<std::shared_ptr<RemoteFileClient>> connect_nfs(
    NfsConnectionSettings settings, FileRoute &route, cardio::cancellation stop) {
  auto options = nfs_open_options(settings);
  co_await route.connect_tcp(stop);
  if (route.tcp) options = co_await forward_nfs_ssh_ports_async(route.tcp, std::move(options), stop);
  co_return co_await open_nfs_server_async(std::move(options), stop);
}

static cardio::promise<std::shared_ptr<RemoteFileClient>> open_routed(
    OpenFileService open, std::shared_ptr<FileRoute> route, cardio::cancellation stop) {
  std::exception_ptr failure;
  try {
    co_return co_await open(stop);
  } catch (...) {
    failure = std::current_exception();
  }
  co_await route->close();
  std::rethrow_exception(failure);
}
#endif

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
                                    const std::string &address, cardio::cancellation stop,
                                    bool allow_anonymous = false) {
  if (username.empty()) username = g_get_user_name();
  wxDialog dialog(wxTheApp->GetTopWindow(), wxID_ANY, caption);
  const auto gap = dialog.FromDIP(8);
  auto *layout = new wxBoxSizer(wxVERTICAL);
  layout->Add(new wxStaticText(&dialog, wxID_ANY, wxString::FromUTF8(address)), 0, wxALL, gap);
  auto *fields = new wxFlexGridSizer(2, gap, gap);
  fields->AddGrowableCol(1);
  auto *user = new wxTextCtrl(&dialog, wxID_ANY, wxString::FromUTF8(username));
  auto *password = new wxTextCtrl(&dialog, wxID_ANY, "", wxDefaultPosition,
                                   dialog.FromDIP(wxSize(245, -1)), wxTE_PASSWORD);
  fields->Add(new wxStaticText(&dialog, wxID_ANY, _("User name")), 0, wxALIGN_CENTER_VERTICAL);
  fields->Add(user, 1, wxEXPAND);
  fields->Add(new wxStaticText(&dialog, wxID_ANY, _("Password")), 0, wxALIGN_CENTER_VERTICAL);
  fields->Add(password, 1, wxEXPAND);
  layout->Add(fields, 0, wxEXPAND | wxLEFT | wxRIGHT, gap);
  if (allow_anonymous) {
    auto *anonymous = new wxButton(&dialog, wxID_ANY, _("&anonymous"));
    anonymous->Bind(wxEVT_BUTTON, [user, password](wxCommandEvent &) {
      user->ChangeValue("anonymous");
      password->SetFocus();
    });
    layout->Add(anonymous, 0, wxTOP | wxLEFT, gap);
  }
  layout->Add(dialog.CreateButtonSizer(wxOK | wxCANCEL), 0, wxALL | wxEXPAND, gap);
  dialog.SetSizerAndFit(layout);
  password->SetFocus();
  if (dialog.ShowModal() != wxID_OK) throw std::runtime_error("Login canceled");
  stop.throw_if_cancellation_requested();
  username = user->GetValue().Trim(true).Trim(false).utf8_string();
  if (username.empty()) throw std::invalid_argument("User name is required");
  return password->GetValue().utf8_string();
}

static cardio::promise<std::shared_ptr<RemoteFileClient>> connect_ftp(
    FtpConnectionSettings settings, [[maybe_unused]] FileRoute &route, cardio::cancellation stop) {
  stop.throw_if_cancellation_requested();
  FtpClientOpenOptions options;
  options.password = request_password(_("FTP password"), settings.username, settings.address, stop, true);
  options.connection = std::move(settings);
#ifdef __WXGTK__
  co_await route.connect_socks(options.connection.address, stop);
  options.proxy = route.socks;
#endif
  options.confirm_certificate = confirm_certificate;
  co_return co_await open_ftp_client_async(std::move(options), stop);
}

static cardio::promise<std::shared_ptr<RemoteFileClient>> connect_http(
    HttpConnectionSettings settings, [[maybe_unused]] FileRoute &route, cardio::cancellation stop) {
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
#ifdef __WXGTK__
  co_await route.connect_socks(settings.address, stop);
  options.proxy = route.socks;
#endif
  options.confirm_certificate = confirm_certificate;
  co_return co_await open_http_client_async(std::move(options), stop);
}

static cardio::promise<std::shared_ptr<RemoteFileClient>> connect_webdav(
    WebdavConnectionSettings settings, [[maybe_unused]] FileRoute &route, cardio::cancellation stop) {
  stop.throw_if_cancellation_requested();
  WebdavClientOpenOptions options;
  if (settings.authentication != WebdavAuthentication::none)
    options.password = request_password(_("WebDAV password"), settings.username, settings.address, stop);
  options.connection = std::move(settings);
#ifdef __WXGTK__
  co_await route.connect_socks(options.connection.address, stop);
  options.proxy = route.socks;
#endif
  options.confirm_certificate = confirm_certificate;
  co_return co_await open_webdav_client_async(std::move(options), stop);
}

static cardio::promise<std::shared_ptr<RemoteFileClient>> connect_smb(
    SmbConnectionSettings settings, [[maybe_unused]] FileRoute &route, cardio::cancellation stop) {
  stop.throw_if_cancellation_requested();
  if (settings.address.empty()) throw std::invalid_argument("SMB server address is required");
  if (!settings.validation_errors.empty()) throw std::invalid_argument(settings.validation_errors.front());
  SmbClientOpenOptions options;
  options.password = request_password(_("SMB password"), settings.username, settings.address, stop);
  options.connection = std::move(settings);
#ifdef __WXGTK__
  co_await route.connect_tcp(stop);
  if (route.tcp) {
    options.connection.port = co_await forward_ssh_tcp_port_async(
        route.tcp, options.connection.address, static_cast<std::uint16_t>(options.connection.port), stop);
    options.connection.address = "127.0.0.1";
  }
#endif
  co_return co_await open_smb_server_async(std::move(options), stop);
}

static cardio::promise<std::shared_ptr<RemoteFileClient>> invalid_profile(const std::string &message) {
  throw std::invalid_argument(message);
}

static WxFileService build_service(const std::string &type, const SettingsStore &store,
                                   [[maybe_unused]] const std::filesystem::path &path,
                                   [[maybe_unused]] const std::string &known_hosts,
                                   std::vector<std::string> errors) {
  auto route = std::make_shared<FileRoute>();
#ifdef __WXGTK__
  route->gateway = ssh_proxy_connection_settings(store);
  route->known_hosts = known_hosts;
  if (!route->gateway.validation_errors.empty()) errors.push_back(route->gateway.validation_errors.front());
#else
  const auto gateway = ssh_proxy_settings(store);
  if (gateway.enabled || !gateway.validation_errors.empty())
    errors.emplace_back("This file service requires a direct connection. SSH proxy is configured.");

#endif
  TransferWindowOptions options;
#ifdef __WXGTK__
  options.profile = std::make_shared<WxFileProfile>(path, std::make_shared<SettingsStore>(store), known_hosts);
#endif
  std::string service;
  OpenFileService open;
#ifdef __WXGTK__
  if (type == "sftp") {
    auto settings = sftp_connection_settings(store);
    service = "SFTP";
    options.hash_transport = [route] { return route->active.lock(); };
    options.local_directory = settings.local_directory;
    options.remote_directory = settings.remote_directory;
    open = [settings, route](cardio::cancellation stop) { return connect_sftp(settings, *route, stop); };
  } else
#endif
  if (type == "http") {
    auto settings = http_connection_settings(store);
    service = settings.scheme == "https" ? "HTTPS" : "HTTP";
    options.local_directory = settings.local_directory;
    options.remote_directory = settings.start_url;
    options.stop = stop_http_client_async;
    open = [settings, route](cardio::cancellation stop) { return connect_http(settings, *route, stop); };
  } else if (type == "webdav") {
    auto settings = webdav_connection_settings(store);
    service = "WebDAV";
    options.local_directory = settings.local_directory;
    options.remote_directory = settings.remote_directory;
    options.stop = stop_webdav_client_async;
    open = [settings, route](cardio::cancellation stop) { return connect_webdav(settings, *route, stop); };
  } else if (type == "nfs") {
    auto settings = nfs_connection_settings(store);
    service = "NFS";
    options.local_directory = settings.local_directory;
    options.remote_directory = settings.version == "4.0" ? settings.namespace_path : settings.export_path;
    if (options.remote_directory.empty()) options.remote_directory = "/";
    options.stop = stop_nfs_client_async;
#ifdef __WXGTK__
    open = [settings, route](cardio::cancellation stop) { return connect_nfs(settings, *route, stop); };
#else
    open = [settings](cardio::cancellation stop) {
      return open_nfs_server_async(nfs_open_options(settings), stop);
    };
#endif
  } else if (type == "smb") {
    auto settings = smb_connection_settings(store);
    service = "SMB";
    options.local_directory = settings.local_directory;
    options.remote_directory = settings.remote_directory;
    options.stop = stop_smb_client_async;
    open = [settings, route](cardio::cancellation stop) { return connect_smb(settings, *route, stop); };
  } else {
    append_ftp_connection_warnings(store, &errors);
    auto settings = ftp_connection_settings(store);
    service = settings.tls_mode == FtpTlsMode::none ? "FTP" : "FTPS";
    options.local_directory = settings.local_directory;
    options.remote_directory = settings.remote_directory;
    options.stop = stop_ftp_client_async;
    open = [settings, route](cardio::cancellation stop) { return connect_ftp(settings, *route, stop); };
  }
#ifdef __WXGTK__
  options.local_directory = resolve_file_transfer_local_directory(store, options.local_directory);
  open = [route, factory = std::move(open)](cardio::cancellation stop) {
    return open_routed(factory, route, stop);
  };
  options.stop = [route, stop_client = std::move(options.stop)](std::shared_ptr<RemoteFileClient> client)
      -> cardio::promise<void> {
    std::exception_ptr failure;
    try {
      if (stop_client) co_await stop_client(std::move(client));
    } catch (...) { failure = std::current_exception(); }
    co_await route->close();
    if (failure) std::rethrow_exception(failure);
  };
#endif
  if (!errors.empty()) {
    open = [message = errors.front()](cardio::cancellation) { return invalid_profile(message); };
  }
  return {std::move(service), std::move(open), std::move(options)};
}

#ifdef __WXGTK__
WxFileService prepare_wx_file_service(const WxFileProfile &profile) {
  auto type = setting_string_value_or_default(*profile.store, general_type_setting_key(), "");
  if (type == "ssh") type = "sftp";
  if (!settings_theme_is_resolved(*profile.store)) throw std::invalid_argument("Unknown theme");
  return build_service(type, *profile.store, profile.path, profile.known_hosts, {});
}
#endif

bool open_wx_file_profile(const std::filesystem::path &path, const std::filesystem::path &defaults,
                          const SettingsStore *draft, const std::string &known_hosts,
                          std::function<void()> closed) {
  std::vector<std::string> errors;
  SettingsStore saved;
  std::string type;
  if (draft) {
    type = setting_string_value_or_default(*draft, general_type_setting_key(), "");
  } else {
#ifdef __WXGTK__
    auto loaded = load_settings({.config_path = path, .startup_config_path = std::nullopt,
                                 .global_config_path = defaults}, 12);
    if (!loaded.loaded) errors = std::move(loaded.warnings);
    saved = std::move(loaded.store);
    type = setting_string_value_or_default(saved, general_type_setting_key(), "");
#else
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
#endif
  }
  if (type != "sftp" && type != "ftp" && type != "http" && type != "webdav" && type != "smb" && type != "nfs") return false;
  const auto &store = draft ? *draft : saved;
#ifndef __WXGTK__
  if (type == "sftp") return false;
#endif
  auto [service, open, options] = build_service(type, store, path, known_hosts, std::move(errors));
  // Keep the dispatcher until the wx frame and its completed promises are released.
  options.closed = [runtime = terminal_dispatcher(), done = std::move(closed)] {
    wxTheApp->CallAfter(done);
  };
  WxTransferWindow *window = nullptr;
  show_transfer_window(window, service, std::move(open), std::move(options));
  return true;
}

}
