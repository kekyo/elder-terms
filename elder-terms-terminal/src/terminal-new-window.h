// elder-terms: A terminal application, inspired by personal computing in the 1990s.
// Copyright (c) Kouji Matsui. (@kekyo@mi.kekyo.net)
// Under MIT.
// https://github.com/kekyo/elder-terms/

#pragma once

#include "../../shared/src/connection-runtime/launch-options.h"
#include <elder-terms/settings.h>
#include <iostream>

namespace elder_terms {

/**
 * Resolves the configured New Window connection for both terminal front ends.
 * @param options Command line with any explicit configuration paths.
 * @returns False for a name that is not a single connection file stem.
 */
inline bool select_new_window_connection(LaunchOptions *options) {
  if (!options->new_window || options->config_path.has_value() ||
      options->startup_config_path.has_value()) {
    return true;
  }
  const auto global_path = default_global_config_path();
  const auto global = load_global_settings(global_path, 12.0);
  const auto name = application_new_window_connection(global.store);
  if (name.empty()) {
    return true;
  }
  // A connection name is a repository file stem, never an arbitrary path.
  if (std::filesystem::path(name).filename() != name || name == "." ||
      name == ".." || name.find('\\') != std::string::npos) {
    std::cerr << "Error: invalid New Window connection name: " << name << '\n';
    return false;
  }
  options->config_path = global_path.parent_path() / "connections" /
                         (name + ".ini");
  return true;
}
}
