// elder-terms: A terminal application, inspired by personal computing in the 1990s.
// Copyright (c) Kouji Matsui. (@kekyo@mi.kekyo.net)
// Under MIT.
// https://github.com/kekyo/elder-terms/

#pragma once

#include <elder-terms/settings/webdav-settings.h>
#include <memory>
#include <string_view>

namespace elder_terms {

/**
 * Formats the connection editor's WebDAV URL including the initial folder.
 * @param settings Resolved values from the active draft.
 * @returns An escaped URL, or an empty string for an incomplete or invalid draft.
 */
inline std::string webdav_url_preview(const WebdavConnectionSettings &settings) {
  if (settings.address.empty() || !settings.validation_errors.empty()) return {};
  auto host = settings.address;
  if (host.find(':') != std::string::npos && !host.starts_with('[')) host = "[" + host + "]";
  const auto base = std::unique_ptr<gchar, decltype(&g_free)>(
      g_uri_unescape_string(settings.base_path.c_str(), "/\\"), g_free);
  if (!base) return {};
  std::string path(base.get());
  if (path.ends_with('/')) path.pop_back();
  path += settings.remote_directory;
  if (settings.remote_directory.size() > 1 && path.ends_with('/')) path.pop_back();
  const auto encoded = std::unique_ptr<gchar, decltype(&g_free)>(
      g_uri_escape_string(path.c_str(), "/", FALSE), g_free);
  if (!encoded) return {};
  const auto url = settings.scheme + "://" + host + ":" + std::to_string(settings.port) + encoded.get();
  const auto uri = std::unique_ptr<GUri, decltype(&g_uri_unref)>(
      g_uri_parse(url.c_str(), G_URI_FLAGS_ENCODED, nullptr), g_uri_unref);
  if (!uri || !g_uri_get_host(uri.get()) || std::string_view(g_uri_get_host(uri.get())).find('%') != std::string_view::npos)
    return {};
  return url;
}

} // namespace elder_terms
