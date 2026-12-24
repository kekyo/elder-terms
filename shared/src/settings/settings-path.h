// elder-terms: A terminal application, inspired by personal computing in the 1990s.
// Copyright (c) Kouji Matsui. (@kekyo@mi.kekyo.net)
// Under MIT.
// https://github.com/kekyo/elder-terms/

#pragma once

#include <filesystem>
#include <string>

namespace elder_terms {

static std::string glib_filename(const std::filesystem::path &path) {
#ifdef _WIN32
  // GLib accepts UTF-8 filenames on Windows; std::filesystem stores UTF-16.
  const auto bytes = path.u8string();
  return std::string(bytes.begin(), bytes.end());
#else
  // Keep native path bytes on Unix, where filename encoding follows the locale.
  return path.string();
#endif
}

} // namespace elder_terms
