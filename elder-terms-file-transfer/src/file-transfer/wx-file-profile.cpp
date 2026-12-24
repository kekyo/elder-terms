// elder-terms: A terminal application, inspired by personal computing in the 1990s.
// Copyright (c) Kouji Matsui. (@kekyo@mi.kekyo.net)
// Under MIT.
// https://github.com/kekyo/elder-terms/

#include "wx-file-profile.h"
#include "wx-transfer-window.h"
#include "../ftp/ftp-client.h"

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

static cardio::promise<std::shared_ptr<RemoteFileClient>> connect_ftp(
    FtpConnectionSettings settings, std::vector<std::string> errors, cardio::cancellation stop) {
  stop.throw_if_cancellation_requested();
  if (!errors.empty()) throw std::runtime_error(errors.front());
  if (settings.username.empty()) settings.username = g_get_user_name();
  wxPasswordEntryDialog dialog(wxTheApp->GetTopWindow(),
      wxString::FromUTF8(settings.username + "@" + settings.address), _("FTP password"));
  if (dialog.ShowModal() != wxID_OK) throw std::runtime_error("FTP login canceled");
  stop.throw_if_cancellation_requested();
  FtpClientOpenOptions options;
  options.connection = std::move(settings);
  options.password = dialog.GetValue().utf8_string();
  options.confirm_certificate = confirm_certificate;
  co_return co_await open_ftp_client_async(std::move(options), stop);
}

bool open_wx_file_profile(const std::filesystem::path &path, const std::filesystem::path &defaults,
                          std::function<void()> closed) {
  const auto utf8 = path.u8string();
  const std::string filename(utf8.begin(), utf8.end());
  std::unique_ptr<GKeyFile, decltype(&g_key_file_unref)> file(g_key_file_new(), g_key_file_unref);
  if (!g_key_file_load_from_file(file.get(), filename.c_str(), G_KEY_FILE_NONE, nullptr)) return false;
  std::unique_ptr<gchar, decltype(&g_free)> kind(
      g_key_file_get_string(file.get(), "general", "type", nullptr), g_free);
  if (!kind || std::string_view(kind.get()) != "ftp") return false;

  std::vector<std::string> errors;
  auto gateway_store = create_inherited_settings_store(ssh_proxy_setting_definitions(), defaults);
  load_settings_store_from_key_file(&gateway_store, file.get(), &errors);
  const auto gateway = ssh_proxy_settings(gateway_store);
  if (gateway.enabled || !gateway.validation_errors.empty())
    errors.emplace_back("This file service requires a direct connection. SSH proxy is configured.");

  auto store = create_inherited_settings_store(ftp_connection_setting_definitions(), defaults);
  load_settings_store_from_key_file(&store, file.get(), &errors);
  append_ftp_connection_warnings(store, &errors);
  auto settings = ftp_connection_settings(store);
  const auto service = settings.tls_mode == FtpTlsMode::none ? "FTP" : "FTPS";
  TransferWindowOptions options;
  options.local_directory = settings.local_directory;
  options.remote_directory = settings.remote_directory;
  options.stop = stop_ftp_client_async;
  // Keep the dispatcher until the wx frame and its completed promises are released.
  options.closed = [runtime = std::make_shared<FileDispatcher>(), done = std::move(closed)] {
    wxTheApp->CallAfter(done);
  };
  WxTransferWindow *window = nullptr;
  show_transfer_window(window, service,
      [settings = std::move(settings), errors = std::move(errors)](cardio::cancellation stop) {
        return connect_ftp(settings, errors, stop);
      }, std::move(options));
  return true;
}

}
