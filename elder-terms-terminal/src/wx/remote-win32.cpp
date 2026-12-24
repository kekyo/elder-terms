// elder-terms: A terminal application, inspired by personal computing in the 1990s.
// Copyright (c) Kouji Matsui. (@kekyo@mi.kekyo.net)
// Under MIT.
// https://github.com/kekyo/elder-terms/

#include "remote-win32.h"
#include "serial-win32.h"
#include <elder-terms/settings/ssh-proxy-settings.h>
#include "telnet-win32.h"
#include "terminal-host.h"

namespace elder_terms {

TerminalTransportRequest load_win32_transport(const RemoteConnectionProfile &profile, SshKeyPrompt prompt) {
  const auto path = profile.path.u8string();
  const auto name = std::string(path.begin(), path.end());
  std::unique_ptr<GKeyFile, decltype(&g_key_file_unref)> file(g_key_file_new(), &g_key_file_unref);
  if (!g_key_file_load_from_file(file.get(), name.c_str(), G_KEY_FILE_NONE, nullptr))
    throw std::runtime_error("Cannot read connection file");
  std::unique_ptr<gchar, decltype(&g_free)> type(
      g_key_file_get_string(file.get(), "general", "type", nullptr), g_free);
  const std::string kind = type ? type.get() : "";
  std::vector<std::string> warnings;
  if (kind == "serial") {
    auto store = create_settings_store(serial_connection_setting_definitions());
    load_settings_store_from_key_file(&store, file.get(), &warnings);
    append_serial_connection_warnings(store, &warnings);
    if (!warnings.empty()) throw std::runtime_error(warnings.front());
    return make_win32_serial_request(serial_connection_settings(store));
  }
  if (kind != "ssh" && kind != "telnet") throw std::runtime_error("Unsupported connection type");
  auto gateway_store = create_settings_store(ssh_proxy_setting_definitions());
  load_settings_store_from_key_file(&gateway_store, file.get(), &warnings);
  const auto gateway = ssh_proxy_settings(gateway_store);
  if (!gateway.validation_errors.empty()) throw std::runtime_error(gateway.validation_errors.front());
  if (gateway.enabled && gateway.endpoint.identity_file.empty())
    throw std::runtime_error("Specify an SSH gateway identity file");
  if (kind == "telnet") {
    auto store = create_settings_store(telnet_connection_setting_definitions());
    load_settings_store_from_key_file(&store, file.get(), &warnings);
    append_telnet_connection_warnings(store, &warnings);
    if (!warnings.empty()) throw std::runtime_error(warnings.front());
    const auto settings = telnet_connection_settings(store);
    if (gateway.enabled)
      return make_win32_forwarded_telnet(settings, gateway.endpoint, profile.known_hosts_file,
                                         std::move(prompt));
    return make_win32_telnet_request(settings);
  }
  if (gateway.enabled) throw std::runtime_error("Nested SSH is unavailable on Windows");
  auto store = create_settings_store(ssh_connection_setting_definitions());
  load_settings_store_from_key_file(&store, file.get(), &warnings);
  append_ssh_connection_warnings(store, &warnings);
  if (!warnings.empty()) throw std::runtime_error(warnings.front());
  const auto settings = ssh_connection_settings(store);
  if (settings.endpoint.identity_file.empty())
    throw std::runtime_error("A private key file is required for SSH on Windows");
  return make_win32_ssh_request(settings, profile.known_hosts_file, std::move(prompt));
}

}
