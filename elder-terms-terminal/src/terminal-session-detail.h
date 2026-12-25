// elder-terms: A terminal application, inspired by personal computing in the 1990s.
// Copyright (c) Kouji Matsui. (@kekyo@mi.kekyo.net)
// Under MIT.
// https://github.com/kekyo/elder-terms/

#pragma once

#include <elder-terms/settings.h>
#include <glib.h>
#include <type_traits>

namespace elder_terms {

/**
 * Describes a terminal endpoint without including any credentials.
 * @param profile Active connection, including port or serial parameters.
 * @returns Localized status text for the selected page.
 */
inline std::string terminal_session_detail(const TerminalConnectionProfile &profile) {
  return std::visit([](const auto &settings) -> std::string {
    using Settings = std::decay_t<decltype(settings)>;
    if constexpr (std::is_same_v<Settings, LocalShellConnectionSettings>) return g_dgettext("elder-terms", "local terminal");
    else if constexpr (std::is_same_v<Settings, TelnetConnectionSettings>)
      return settings.address.empty() ? g_dgettext("elder-terms", "telnet: (unknown)") : "telnet: " + settings.address + ":" + std::to_string(settings.port);
    else if constexpr (std::is_same_v<Settings, SshConnectionSettings>) {
      if (settings.endpoint.address.empty()) return g_dgettext("elder-terms", "ssh: (unknown)");
      return "ssh: " + (settings.endpoint.username.empty() ? std::string() : settings.endpoint.username + "@") +
          settings.endpoint.address + ":" + std::to_string(settings.endpoint.port);
    } else {
      if (settings.device.empty()) return g_dgettext("elder-terms", "serial: (unknown)");
      const char flow = settings.flow_control == SerialFlowControl::xon ? 'x' :
          settings.flow_control == SerialFlowControl::hard ? 'h' : 'n';
      return "serial: " + settings.device + ":" + std::to_string(settings.baudrate) + ":" +
          serial_parity_to_string(settings.parity) + std::to_string(settings.bits) +
          std::to_string(settings.stop_bit) + flow;
    }
  }, profile.settings);
}

}
