// elder-terms: A terminal application, inspired by personal computing in the 1990s.
// Copyright (c) Kouji Matsui. (@kekyo@mi.kekyo.net)
// Under MIT.
// https://github.com/kekyo/elder-terms/

#pragma once

#include "nfs-client.h"
#include <elder-terms/settings/nfs-settings.h>

namespace elder_terms {

/**
 * Converts the selected NFS version, identity and namespace to a direct endpoint.
 * @param settings Effective connection settings with inherited values.
 * @returns Options shared by the GTK and wxWidgets clients.
 * @throws std::invalid_argument If the selected profile has validation errors.
 */
inline NfsClientOpenOptions nfs_open_options(const NfsConnectionSettings &settings) {
  if (!settings.validation_errors.empty()) throw std::invalid_argument(settings.validation_errors.front());
  NfsClientOpenOptions options;
  options.address = settings.address;
  options.version = settings.version == "4.0" ? 4 : settings.version == "2" ? 2 : 3;
  options.nfs_port = static_cast<int>(settings.nfs_port);
  options.mount_port = static_cast<int>(settings.mount_port);
  options.require_reserved_port = settings.require_reserved_port;
  options.filename_encoding = settings.filename_encoding;
  options.known_exports = settings.known_exports;
  if (!settings.export_path.empty()) options.known_exports.push_back(settings.export_path);
  options.discover_exports = settings.discover_exports;
  options.known_namespace_paths = settings.known_namespace_paths;
  if (!settings.namespace_path.empty()) options.known_namespace_paths.push_back(settings.namespace_path);
  options.discover_namespace = settings.discover_namespace;
  options.uid = settings.uid;
  options.gid = settings.gid;
  options.supplementary_gids = settings.supplementary_gids;
  options.connect_timeout_ms = static_cast<int>(settings.connect_timeout_seconds * 1000);
  options.request_timeout_ms = static_cast<int>(settings.request_timeout_seconds * 1000);
  return options;
}

}
