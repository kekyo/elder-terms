// elder-terms: A terminal application, inspired by personal computing in the 1990s.
// Copyright (c) Kouji Matsui. (@kekyo@mi.kekyo.net)
// Under MIT.
// https://github.com/kekyo/elder-terms/

#include <elder-terms/settings/settings-store-io.h>

#include "settings-key-file-write.h"
#include "settings-path.h"
#include "settings-store-inheritance.h"

#include <memory>
#include <stdexcept>

namespace elder_terms {

SettingsStore create_inherited_settings_store(
    const std::vector<SettingDefinition> &definitions, const std::filesystem::path &global_path) {
  auto store = create_settings_store(definitions);
  if (global_path.empty()) return store;
  std::unique_ptr<GKeyFile, decltype(&g_key_file_unref)> file(g_key_file_new(), g_key_file_unref);
  GError *error = nullptr;
  if (!g_key_file_load_from_file(file.get(), glib_filename(global_path).c_str(),
                                 G_KEY_FILE_NONE, &error)) {
    const bool missing = g_error_matches(error, G_FILE_ERROR, G_FILE_ERROR_NOENT);
    const std::string reason = error && error->message ? error->message : "Cannot load global settings";
    g_clear_error(&error);
    if (missing) return store;
    throw std::runtime_error(reason);
  }
  auto inherited = create_settings_store(definitions);
  std::vector<std::string> warnings;
  load_settings_store_from_key_file(&inherited, file.get(), &warnings);
  if (!warnings.empty()) throw std::runtime_error(warnings.front());
  apply_settings_fallbacks(&store, inherited, nullptr);
  return store;
}

SettingsSaveResult save_settings(const SettingsStore &store,
                                 const std::filesystem::path &config_path) {
  if (config_path.empty()) {
    return {
        .saved = false,
        .warnings = {"Warning: failed to save configuration file <empty>: empty path"},
    };
  }

  auto *key_file = g_key_file_new();
  for (const SettingEntry &entry : store.entries) {
    if (entry.loaded) set_key_file_value(key_file, entry);
  }
  for (const MacroRule &rule : store.macro_rules) {
    set_key_file_macro_rule(key_file, rule);
  }
  if (store.hyperlink_settings_configured) {
    g_key_file_set_boolean(key_file, "hyperlink", "enabled",
                           store.hyperlink_actions_enabled ? TRUE : FALSE);
    for (const HyperlinkActionRule &rule : store.hyperlink_rules) {
      set_key_file_hyperlink_rule(key_file, rule);
    }
  }

  GError *error = nullptr;
  gsize length = 0;
  gchar *data = g_key_file_to_data(key_file, &length, &error);
  if (error != nullptr) {
    const std::string message = error->message ? error->message : "unknown error";
    g_clear_error(&error);
    g_key_file_unref(key_file);
    return {
        .saved = false,
        .warnings = {"Warning: failed to save configuration file " +
                     glib_filename(config_path) + ": " + message},
    };
  }

  const gchar *contents = data == nullptr ? "" : data;
  const bool written = g_file_set_contents(glib_filename(config_path).c_str(),
                                            contents, static_cast<gssize>(length), &error);
  g_free(data);
  g_key_file_unref(key_file);
  if (!written) {
    const std::string message = error && error->message ? error->message : "unknown error";
    g_clear_error(&error);
    return {
        .saved = false,
        .warnings = {"Warning: failed to save configuration file " +
                     glib_filename(config_path) + ": " + message},
    };
  }
  return {.saved = true, .warnings = {}};
}

} // namespace elder_terms
