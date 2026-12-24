// elder-terms: A terminal application, inspired by personal computing in the 1990s.
// Copyright (c) Kouji Matsui. (@kekyo@mi.kekyo.net)
// Under MIT.
// https://github.com/kekyo/elder-terms/

#pragma once

#include <elder-terms/settings.h>
#include <algorithm>
#include <cctype>

namespace elder_terms {

static std::string path_string(const std::filesystem::path &path) {
  return path.empty() ? std::string("<empty>") : path.string();
}

static std::string trim_ascii_whitespace(std::string value) {
  const auto first = std::find_if_not(
      value.begin(), value.end(),
      [](unsigned char character) { return std::isspace(character) != 0; });
  const auto last = std::find_if_not(
                        value.rbegin(), value.rend(),
                        [](unsigned char character) {
                          return std::isspace(character) != 0;
                        })
                        .base();
  if (first >= last) {
    return {};
  }
  return std::string(first, last);
}

static bool is_connection_only_key(const SettingKey &key) {
  const SettingKey name = general_name_setting_key();
  const SettingKey icon = general_icon_setting_key();
  const SettingKey id = general_connection_id_setting_key();
  const SettingKey hotkey =
      general_open_connection_hotkey_setting_key();
  return (key.section == name.section && key.name == name.name) ||
         (key.section == icon.section && key.name == icon.name) ||
         (key.section == id.section && key.name == id.name) ||
         (key.section == hotkey.section && key.name == hotkey.name) ||
         (key.section == "general" && key.name == "theme");
}

static bool theme_id_is_valid(const std::string &id) {
  return !id.empty() && std::all_of(id.begin(), id.end(), [](unsigned char c) {
    return g_ascii_isalnum(c) || c == '-' || c == '_';
  });
}

} // namespace elder_terms
