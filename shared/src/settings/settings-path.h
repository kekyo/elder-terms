// elder-terms: A terminal application, inspired by personal computing in the 1990s.
// Copyright (c) Kouji Matsui. (@kekyo@mi.kekyo.net)
// Under MIT.
// https://github.com/kekyo/elder-terms/

#pragma once

#include <filesystem>
#include <string>

namespace elder_terms {

/** @param path Native path. @returns Bytes accepted by GLib file APIs. */
inline std::string glib_filename(const std::filesystem::path &path) {
#ifdef _WIN32
  // GLib accepts UTF-8 filenames on Windows; std::filesystem stores UTF-16.
  const auto bytes = path.u8string();
  return std::string(bytes.begin(), bytes.end());
#else
  // Keep native path bytes on Unix, where filename encoding follows the locale.
  return path.string();
#endif
}

/** @param text UTF-8 path from an INI value. @returns True for an absolute native path. */
inline bool is_absolute_settings_path(const std::string &text) {
  if (text.find('\0') != std::string::npos) return false;
  try {
    return std::filesystem::path(std::u8string(text.begin(), text.end())).is_absolute();
  } catch (const std::filesystem::filesystem_error &) {
    return false;
  }
}

} // namespace elder_terms
