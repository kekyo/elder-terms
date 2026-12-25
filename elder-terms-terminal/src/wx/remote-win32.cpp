// elder-terms: A terminal application, inspired by personal computing in the 1990s.
// Copyright (c) Kouji Matsui. (@kekyo@mi.kekyo.net)
// Under MIT.
// https://github.com/kekyo/elder-terms/

#include "remote-win32.h"
#include "serial-win32.h"
#include <elder-terms/settings/ssh-proxy-settings.h>
#include <elder-terms/settings/settings-store-io.h>
#include "../../../elder-terms/src/connection-catalog.h"
#include "telnet-win32.h"
#include "terminal-host.h"

namespace elder_terms {

TerminalTransportRequest load_win32_transport(const RemoteConnectionProfile &profile, SshCredentialPrompt prompt) {
  const auto path = profile.path.u8string();
  const auto name = std::string(path.begin(), path.end());
  std::unique_ptr<GKeyFile, decltype(&g_key_file_unref)> file(g_key_file_new(), &g_key_file_unref);
  if (!profile.draft && !g_key_file_load_from_file(file.get(), name.c_str(), G_KEY_FILE_NONE, nullptr))
    throw std::runtime_error("Cannot read connection file");
  std::unique_ptr<gchar, decltype(&g_free)> type(
      g_key_file_get_string(file.get(), "general", "type", nullptr), g_free);
  const std::string kind = profile.draft
      ? setting_string_value_or_default(*profile.draft, general_type_setting_key(), "")
      : type ? type.get() : "";
  std::vector<std::string> warnings;
  const auto defaults = profile.global_path.empty()
      ? default_connection_directory().parent_path() / "global.ini" : profile.global_path;
  const auto settings_for = [&](const std::vector<SettingDefinition> &definitions) {
    if (profile.draft) return *profile.draft;
    auto store = create_inherited_settings_store(definitions, defaults);
    load_settings_store_from_key_file(&store, file.get(), &warnings);
    return store;
  };
  if (kind == "serial") {
    auto store = settings_for(serial_connection_setting_definitions());
    append_serial_connection_warnings(store, &warnings);
    if (!warnings.empty()) throw std::runtime_error(warnings.front());
    return make_win32_serial_request(serial_connection_settings(store));
  }
  if (kind != "ssh" && kind != "telnet") throw std::runtime_error("Unsupported connection type");
  auto gateway_store = settings_for(ssh_proxy_setting_definitions());
  const auto gateway = ssh_proxy_settings(gateway_store);
  if (!gateway.validation_errors.empty()) throw std::runtime_error(gateway.validation_errors.front());
  if (kind == "telnet") {
    auto store = settings_for(telnet_connection_setting_definitions());
    append_telnet_connection_warnings(store, &warnings);
    if (!warnings.empty()) throw std::runtime_error(warnings.front());
    const auto settings = telnet_connection_settings(store);
    if (gateway.enabled)
      return make_win32_forwarded_telnet(settings, gateway.endpoint, profile.known_hosts_file,
                                         std::move(prompt));
    return make_win32_telnet_request(settings);
  }
  auto store = settings_for(ssh_connection_setting_definitions());
  append_ssh_connection_warnings(store, &warnings);
  if (!warnings.empty()) throw std::runtime_error(warnings.front());
  const auto settings = ssh_connection_settings(store);
  return make_win32_ssh_request(settings, gateway, profile.known_hosts_file, std::move(prompt));
}

}
