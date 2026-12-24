// elder-terms: A terminal application, inspired by personal computing in the 1990s.
// Copyright (c) Kouji Matsui. (@kekyo@mi.kekyo.net)
// Under MIT.
// https://github.com/kekyo/elder-terms/

#pragma once

#include <glib.h>
#include <string>

namespace elder_terms {

inline std::string glib_error_message(GError *error) {
  if (error == nullptr || error->message == nullptr) {
    return "unknown error";
  }
  return error->message;
}

inline std::string key_file_string(GKeyFile *key_file,
                                   const std::string &group,
                                   const char *key, GError **error) {
  gchar *value = g_key_file_get_string(key_file, group.c_str(), key, error);
  if (value == nullptr) {
    return {};
  }
  std::string result = value;
  g_free(value);
  return result;
}

} // namespace elder_terms
