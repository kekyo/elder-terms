// elder-terms: A terminal application, inspired by personal computing in the 1990s.
// Copyright (c) Kouji Matsui. (@kekyo@mi.kekyo.net)
// Under MIT.
// https://github.com/kekyo/elder-terms/

#include <elder-terms/settings/local-session-settings.h>

#include "settings-path.h"
#include "settings-store-inheritance.h"

#include <memory>
#include <system_error>

namespace elder_terms {

SettingsStore create_local_shell_profile(const SettingsStore &inherited) {
  auto store = create_settings_store(local_shell_connection_setting_definitions());
  apply_settings_fallbacks(&store, inherited, nullptr);
  return store;
}

LocalShellSettingsLoadResult load_local_shell_settings(
    const std::filesystem::path &path, const SettingsStore &inherited) {
  LocalShellSettingsLoadResult result;
  result.store = create_local_shell_profile(inherited);

  std::error_code status_error;
  if (std::filesystem::is_directory(path, status_error)) {
    result.status = LocalShellSettingsLoadStatus::read_error;
    result.error = "Settings path is a directory: " + glib_filename(path);
    return result;
  }

  std::unique_ptr<GKeyFile, decltype(&g_key_file_unref)> file(g_key_file_new(), &g_key_file_unref);
  GError *error = nullptr;
  if (!g_key_file_load_from_file(file.get(), glib_filename(path).c_str(),
                                  G_KEY_FILE_NONE, &error)) {
    result.status = g_error_matches(error, G_FILE_ERROR, G_FILE_ERROR_NOENT)
        ? LocalShellSettingsLoadStatus::file_missing
        : error && error->domain == G_KEY_FILE_ERROR
            ? LocalShellSettingsLoadStatus::syntax_error
            : LocalShellSettingsLoadStatus::read_error;
    result.error = error && error->message ? error->message : "Failed to load settings file";
    g_clear_error(&error);
    return result;
  }

  gchar *raw_type = g_key_file_get_string(file.get(), "general", "type", &error);
  if (error != nullptr) {
    const bool absent = g_error_matches(error, G_KEY_FILE_ERROR, G_KEY_FILE_ERROR_GROUP_NOT_FOUND) ||
                        g_error_matches(error, G_KEY_FILE_ERROR, G_KEY_FILE_ERROR_KEY_NOT_FOUND);
    if (!absent) {
      result.status = LocalShellSettingsLoadStatus::invalid_value;
      result.error = error->message ? error->message : "Invalid connection type";
      g_clear_error(&error);
      g_free(raw_type);
      return result;
    }
    g_clear_error(&error);
  } else if (raw_type != nullptr && std::string(raw_type) != "local") {
    result.status = LocalShellSettingsLoadStatus::connection_kind_mismatch;
    result.error = "Connection type is not local: " + std::string(raw_type);
    g_free(raw_type);
    return result;
  }
  g_free(raw_type);

  load_settings_store_from_key_file(&result.store, file.get(), &result.warnings);
  if (!result.warnings.empty()) {
    result.status = LocalShellSettingsLoadStatus::invalid_value;
    result.error = result.warnings.front();
    return result;
  }
  for (const auto &entry : result.store.entries) {
    if (entry.validation_error.empty()) continue;
    result.status = LocalShellSettingsLoadStatus::invalid_value;
    result.error = "Invalid inherited [" + entry.definition.key.section + "] " +
                   entry.definition.key.name + ": " + entry.validation_error;
    return result;
  }
  load_connection_rules_from_key_file(&result.store, file.get(), &result.warnings);
  result.settings = local_shell_connection_settings(result.store);
  result.status = LocalShellSettingsLoadStatus::loaded;
  return result;
}

} // namespace elder_terms
