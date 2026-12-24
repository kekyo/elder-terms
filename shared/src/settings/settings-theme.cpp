// elder-terms: A terminal application, inspired by personal computing in the 1990s.
// Copyright (c) Kouji Matsui. (@kekyo@mi.kekyo.net)
// Under MIT.
// https://github.com/kekyo/elder-terms/

#include "settings-theme-internal.h"
#include "settings-key-file-read.h"
#include "settings-path.h"

#include <set>
#include <sstream>
#include <utility>

namespace elder_terms {

bool setting_is_inheritable(const SettingKey &key) {
  if (is_connection_only_key(key)) return false;
  const auto application = application_setting_definitions();
  return std::none_of(application.begin(), application.end(), [&key](const auto &definition) {
    return definition.key.section == key.section && definition.key.name == key.name;
  });
}

SettingKey general_theme_setting_key() {
  return make_setting_key("general", "theme");
}

std::string selected_settings_theme(const SettingsStore &store) {
  return setting_string_value_or_default(store, general_theme_setting_key(), "");
}

SettingsStore create_theme_settings(const SettingsStore &global) {
  std::vector<SettingDefinition> definitions;
  for (const auto &entry : global.entries) {
    if (setting_is_inheritable(entry.definition.key)) definitions.push_back(entry.definition);
  }
  auto result = create_settings_store(std::move(definitions));
  rebase_settings_store_fallbacks(&result, global);
  return result;
}

SettingsThemeCatalog load_settings_themes(const std::filesystem::path &path,
                                          const SettingsStore &global) {
  SettingsThemeCatalog result;
  GKeyFile *file = g_key_file_new();
  GError *error = nullptr;
  gchar *contents = nullptr;
  gsize size = 0;
  const bool read = g_file_get_contents(glib_filename(path).c_str(), &contents, &size, &error);
  if (!read || !g_key_file_load_from_data(file, contents, size, G_KEY_FILE_NONE, &error)) {
    if (!g_error_matches(error, G_FILE_ERROR, G_FILE_ERROR_NOENT)) {
      result.loaded = false;
      result.warnings.push_back("Failed to read themes " + path_string(path) + ": " + glib_error_message(error));
    }
    g_clear_error(&error);
    g_free(contents);
    g_key_file_unref(file);
    return result;
  }
  // GKeyFile merges repeated groups. Inspect the same bytes before accepting
  // IDs so two definitions cannot silently become one theme.
  std::istringstream input(std::string(contents, size));
  g_free(contents);
  std::set<std::string> declared_groups;
  std::string line;
  while (std::getline(input, line)) {
    const auto header = trim_ascii_whitespace(line);
    if (header.starts_with('[') && header.ends_with(']') && !declared_groups.insert(header).second)
      result.warnings.push_back("Duplicate theme section/ID: " + header);
  }
  gsize count = 0;
  gchar **groups = g_key_file_get_groups(file, &count);
  std::set<std::string> names;
  for (gsize index = 0; index < count; ++index) {
    const std::string group = groups[index];
    if (!group.starts_with("theme.")) {
      result.warnings.push_back("Unknown theme section: " + group);
      continue;
    }
    const auto suffix = group.substr(6);
    if (suffix.find('.') != std::string::npos) continue;
    auto name = key_file_string(file, group, "name", &error);
    if (error || !theme_id_is_valid(suffix) || trim_ascii_whitespace(name).empty() ||
        !names.insert(trim_ascii_whitespace(name)).second) {
      result.warnings.push_back("Invalid or duplicate theme ID/name: " + group);
      g_clear_error(&error);
    }
    result.themes.push_back({.id = suffix, .name = name, .store = create_theme_settings(global)});
  }
  for (gsize index = 0; index < count; ++index) {
    const std::string group = groups[index];
    if (!group.starts_with("theme.")) continue;
    const auto split = group.find('.', 6);
    const auto id = group.substr(6, split == std::string::npos ? split : split - 6);
    const auto found = std::find_if(result.themes.begin(), result.themes.end(),
        [&id](const auto &theme) { return theme.id == id; });
    if (found == result.themes.end()) {
      result.warnings.push_back("Theme has no name section: " + group);
      continue;
    }
    GKeyFile *values = g_key_file_new();
    gsize key_count = 0;
    gchar **keys = g_key_file_get_keys(file, group.c_str(), &key_count, nullptr);
    for (gsize key_index = 0; key_index < key_count; ++key_index) {
      const std::string key = keys[key_index];
      if (split == std::string::npos && key == "name") continue;
      const std::string section = split == std::string::npos ? "" : group.substr(split + 1);
      const auto entry = std::find_if(found->store.entries.begin(), found->store.entries.end(),
          [&section, &key](const auto &value) {
            return value.definition.key.section == section && value.definition.key.name == key;
          });
      if (entry == found->store.entries.end()) {
        result.warnings.push_back("Unknown or non-inheritable theme setting: [" + group + "] " + key);
        continue;
      }
      gchar *raw = g_key_file_get_value(file, group.c_str(), key.c_str(), nullptr);
      g_key_file_set_value(values, section.c_str(), key.c_str(), raw);
      g_free(raw);
    }
    std::vector<std::string> warnings;
    load_settings_store_from_key_file(&found->store, values, &warnings);
    for (const auto &warning : warnings) result.warnings.push_back(found->name + ": " + warning);
    g_strfreev(keys);
    g_key_file_unref(values);
  }
  g_strfreev(groups);
  g_key_file_unref(file);
  for (const auto &theme : result.themes)
    if (terminal_key_bindings_conflict(theme.store)) result.warnings.push_back(theme.name + ": Conflicting terminal key bindings");
  result.loaded = result.warnings.empty();
  return result;
}

bool rebase_settings_theme(SettingsStore *store,
                           std::shared_ptr<const SettingsThemeContext> context) {
  auto fallbacks = create_theme_settings(context->global);
  const auto id = selected_settings_theme(*store);
  const auto found = std::find_if(context->catalog.themes.begin(), context->catalog.themes.end(),
      [&id](const auto &theme) { return theme.id == id; });
  const bool resolved = id.empty() || (found != context->catalog.themes.end() && context->catalog.loaded);
  if (found != context->catalog.themes.end()) {
    for (auto &entry : fallbacks.entries) {
      const auto value = std::find_if(found->store.entries.begin(), found->store.entries.end(),
          [&entry](const auto &candidate) {
            return candidate.loaded && candidate.definition.key.section == entry.definition.key.section &&
                candidate.definition.key.name == entry.definition.key.name;
          });
      if (value == found->store.entries.end()) continue;
      entry.value = value->value;
      entry.validation_error = value->validation_error;
      entry.invalid_raw_value = value->invalid_raw_value;
      entry.fallback_source = SettingValueSource::theme;
      entry.fallback_theme_id = found->id;
      entry.fallback_theme_name = found->name;
    }
  }
  rebase_settings_store_fallbacks(store, fallbacks);
  for (auto &entry : store->entries) {
    if (entry.definition.key.section != "general" || entry.definition.key.name != "theme") continue;
    entry.validation_error = resolved ? "" : "Unresolved theme: " + id;
  }
  store->theme_context = std::move(context);
  return resolved;
}

} // namespace elder_terms
