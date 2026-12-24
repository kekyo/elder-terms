// elder-terms: A terminal application, inspired by personal computing in the 1990s.
// Copyright (c) Kouji Matsui. (@kekyo@mi.kekyo.net)
// Under MIT.
// https://github.com/kekyo/elder-terms/

#include <elder-terms/settings/ssh-proxy-settings.h>
#include "validation-issues.h"
#include <elder-terms/settings/general-settings.h>
#include <elder-terms/settings/ftp-settings.h>
#include <elder-terms/settings/nfs-settings.h>
#include <elder-terms/settings/smb-settings.h>

#include <algorithm>
#include <utility>

#define GETTEXT_PACKAGE "elder-terms"
#include <glib/gi18n-lib.h>

namespace elder_terms {

SshProxySettings ssh_proxy_connection_settings(const SettingsStore &store) {
  const auto kind = general_connection_kind(store);
  if (kind == ConnectionKind::local_shell || kind == ConnectionKind::serial) return {};
  auto result = ssh_proxy_settings(store);
  if (result.enabled && kind == ConnectionKind::ftp &&
      ftp_connection_settings(store).data_connection_mode == FtpDataConnectionMode::active)
    add_validation_issue(result, {ssh_proxy_setting_key("enabled"), ftp_data_connection_mode_setting_key()},
        _("SSH proxy requires passive FTP/FTPS; select Passive or disable SSH proxy"));
  if (result.enabled && kind == ConnectionKind::nfs && nfs_connection_settings(store).require_reserved_port)
    add_validation_issue(result, {ssh_proxy_setting_key("enabled"), nfs_setting_key("require_reserved_port")},
        _("SSH proxy cannot require reserved NFS source ports; disable the reserved-port requirement or SSH proxy"));
  if (result.enabled && kind == ConnectionKind::smb && smb_connection_settings(store).version == "1")
    add_validation_issue(result, {ssh_proxy_setting_key("enabled"), smb_setting_key("version")},
        _("SSH proxy is unavailable with SMB 1; select SMB 2/3 or disable SSH proxy"));
  return result;
}

} // namespace elder_terms
