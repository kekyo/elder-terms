// elder-terms: A terminal application, inspired by personal computing in the 1990s.
// Copyright (c) Kouji Matsui. (@kekyo@mi.kekyo.net)
// Under MIT.
// https://github.com/kekyo/elder-terms/

#pragma once

#include <algorithm>
#include <glib.h>
#include <string>
#include <vector>

namespace elder_terms {

/**
 * Launches a configured link or macro action without shell interpretation.
 * @param command The fixed executable from the connection settings.
 * @param arguments Individual expanded arguments, excluding argv[0].
 * @returns An empty string on success, otherwise a description of the failure.
 */
inline std::string spawn_terminal_command(std::string command,
                                          std::vector<std::string> arguments) {
  if (command.find('\0') != std::string::npos ||
      std::any_of(arguments.begin(), arguments.end(),
                  [](const std::string &argument) {
                    return argument.find('\0') != std::string::npos;
                  })) {
    return "command contains a NUL byte";
  }

  std::vector<gchar *> argv;
  argv.reserve(arguments.size() + 2);
  argv.push_back(command.data());
  for (std::string &argument : arguments) {
    argv.push_back(argument.data());
  }
  argv.push_back(nullptr);

  GError *error = nullptr;
  if (!g_spawn_async(nullptr, argv.data(), nullptr, G_SPAWN_SEARCH_PATH,
                     nullptr, nullptr, nullptr, &error)) {
    const std::string detail =
        error == nullptr || error->message == nullptr
            ? std::string("unknown spawn error")
            : std::string(error->message);
    g_clear_error(&error);
    return detail;
  }
  return {};
}

} // namespace elder_terms
