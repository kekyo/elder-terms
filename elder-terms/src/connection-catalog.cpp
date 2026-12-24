// elder-terms: A terminal application, inspired by personal computing in the 1990s.
// Copyright (c) Kouji Matsui. (@kekyo@mi.kekyo.net)
// Under MIT.
// https://github.com/kekyo/elder-terms/

#include "connection-catalog.h"
#include <elder-terms/settings/http-settings.h>
#include <elder-terms/settings/smb-settings.h>
#include <elder-terms/settings/nfs-settings.h>

#include <algorithm>
#include <memory>
#include <system_error>

#include <glib.h>

#include <elder-terms/settings/local-session-settings.h>

#define GETTEXT_PACKAGE "elder-terms"
#include <glib/gi18n-lib.h>

namespace elder_terms {

static std::filesystem::path path_from_utf8(const std::string &value) {
  return std::filesystem::path(std::u8string(value.begin(), value.end()));
}

static std::string utf8_from_path(const std::filesystem::path &path) {
#ifdef _WIN32
  const auto bytes = path.u8string();
  return std::string(bytes.begin(), bytes.end());
#else
  return path.string();
#endif
}

static std::string trim_ascii_whitespace(const std::string &value) {
  const auto first = std::find_if_not(
      value.begin(), value.end(),
      [](unsigned char character) { return g_ascii_isspace(character); });
  const auto last = std::find_if_not(
      value.rbegin(), value.rend(),
      [](unsigned char character) { return g_ascii_isspace(character); })
                        .base();
  return first < last ? std::string(first, last) : std::string();
}

std::filesystem::path default_connection_directory() {
  return path_from_utf8(g_get_user_config_dir()) / "elder-terms" /
         "connections";
}

std::vector<ConnectionProfile>
list_connection_profiles(const std::filesystem::path &directory) {
  std::vector<ConnectionProfile> profiles;
  std::error_code iterator_error;
  std::filesystem::directory_iterator iterator(directory, iterator_error);
  if (iterator_error) {
    return profiles;
  }

  for (const std::filesystem::directory_entry &entry : iterator) {
    std::error_code type_error;
    if (!entry.is_regular_file(type_error) || type_error ||
        entry.path().extension() != ".ini") {
      continue;
    }
    profiles.push_back({
        .name = utf8_from_path(entry.path().stem()),
        .path = entry.path(),
    });
  }
  std::sort(profiles.begin(), profiles.end(),
            [](const ConnectionProfile &left,
               const ConnectionProfile &right) {
              return left.name < right.name;
            });
  return profiles;
}

ConnectionNameValidationResult validate_connection_name(
    const std::string &candidate,
    const std::vector<ConnectionProfile> &profiles,
    const std::optional<std::filesystem::path> &current_path) {
  ConnectionNameValidationResult result{
      .valid = false,
      .name = trim_ascii_whitespace(candidate),
      .error = {},
  };
  if (result.name.empty()) {
    result.error = _("Connection name must not be empty");
    return result;
  }
  if (result.name == "." || result.name == "..") {
    result.error = _("Connection name must not be a relative path");
    return result;
  }
  if (result.name.find('/') != std::string::npos ||
      result.name.find('\0') != std::string::npos) {
    result.error = _("Connection name must not contain a path separator");
    return result;
  }

  const auto duplicate = std::find_if(
      profiles.begin(), profiles.end(),
      [&result, &current_path](const ConnectionProfile &profile) {
        return profile.name == result.name &&
               (!current_path.has_value() ||
                profile.path != current_path.value());
      });
  if (duplicate != profiles.end()) {
    result.error = _("A connection with this name already exists");
    return result;
  }
  result.valid = true;
  return result;
}

static void add_error(ConnectionSaveResult *result,
                      const std::string &message) {
  result->warnings.push_back("Warning: " + message);
}

static bool has_parent_component(const std::filesystem::path &path) {
  return std::find(path.begin(), path.end(), std::filesystem::path("..")) !=
         path.end();
}

static ConnectionSaveResult save_connection_profile(
    const std::filesystem::path &directory,
    const std::optional<std::filesystem::path> &original_path,
    const std::string &name, const std::string &kind,
    const SettingsStore &store) {
  ConnectionSaveResult result;
  if (kind != "local" && kind != "ssh" && kind != "telnet" &&
      kind != "serial" && kind != "ftp" && kind != "http" &&
      kind != "webdav" && kind != "smb" && kind != "nfs") {
    add_error(&result, "unsupported connection type");
    return result;
  }
  if (directory.empty()) {
    add_error(&result, "connection directory is empty");
    return result;
  }
  if (original_path &&
      (has_parent_component(*original_path) ||
       original_path->parent_path().lexically_normal() !=
           directory.lexically_normal() ||
       original_path->extension() != ".ini")) {
    add_error(&result, "existing profile path is outside the connection directory");
    return result;
  }

  const auto profiles = list_connection_profiles(directory);
  const auto validation = validate_connection_name(name, profiles, original_path);
  if (!validation.valid) {
    add_error(&result, validation.error);
    return result;
  }
  if (validation.name.find_first_of("\\:<>\"|?*") != std::string::npos ||
      validation.name.back() == '.') {
    add_error(&result, "connection name contains a Windows path character");
    return result;
  }
  const auto target = directory / path_from_utf8(validation.name + ".ini");
  if (original_path && *original_path != target) {
    add_error(&result, "existing profile cannot be renamed by saving");
    return result;
  }
  std::error_code path_error;
  if (original_path &&
      (!std::filesystem::is_regular_file(*original_path, path_error) ||
       path_error || std::filesystem::is_symlink(*original_path))) {
    add_error(&result, "existing profile is not a regular file");
    return result;
  }
  path_error.clear();
  if (std::filesystem::exists(target, path_error) && !original_path) {
    add_error(&result, "a connection with this name already exists");
    return result;
  }
  if (path_error) {
    add_error(&result, "failed to inspect connection target: " + path_error.message());
    return result;
  }

  std::unique_ptr<GKeyFile, decltype(&g_key_file_unref)> file(
      g_key_file_new(), &g_key_file_unref);
  GError *error = nullptr;
  if (original_path) {
    const auto filename = utf8_from_path(*original_path);
    const auto flags = static_cast<GKeyFileFlags>(
        G_KEY_FILE_KEEP_COMMENTS | G_KEY_FILE_KEEP_TRANSLATIONS);
    if (!g_key_file_load_from_file(file.get(), filename.c_str(), flags, &error)) {
      add_error(&result, "failed to load existing profile: " +
                             std::string(error && error->message ? error->message : "unknown error"));
      g_clear_error(&error);
      return result;
    }
    auto type = std::unique_ptr<gchar, decltype(&g_free)>(
        g_key_file_get_string(file.get(), "general", "type", nullptr), g_free);
    if ((type ? std::string(type.get()) : "local") != kind) {
      add_error(&result, "existing profile has a different connection type");
      return result;
    }
  }

  bool has_kind_setting = false;
  bool has_destination = kind == "local";
  for (const auto &entry : store.entries) {
    const auto &section = entry.definition.key.section;
    const auto &key = entry.definition.key.name;
    if (section == "general" &&
        (key == "name" || key == "type" || key == "connection_id")) continue;
    if (section == kind) {
      has_kind_setting = true;
      const auto destination_key = kind == "serial" ? "device" :
                                   kind == "http" ? "base_url" : "address";
      if (key == destination_key) {
        const auto *value = std::get_if<std::string>(&entry.value);
        has_destination = value && !trim_ascii_whitespace(*value).empty();
      }
    }
    if ((section == kind || !original_path || entry.dirty) &&
        (!entry.validation_error.empty() || entry.invalid_raw_value)) {
      add_error(&result, "invalid connection setting: [" + section + "] " + key);
      return result;
    }
    if (original_path && !entry.dirty) continue;
    if (entry.loaded) {
      if (const auto *value = std::get_if<std::string>(&entry.value))
        g_key_file_set_string(file.get(), section.c_str(), key.c_str(), value->c_str());
      else if (const auto *value = std::get_if<gint64>(&entry.value))
        g_key_file_set_int64(file.get(), section.c_str(), key.c_str(), *value);
      else if (const auto *value = std::get_if<gdouble>(&entry.value))
        g_key_file_set_double(file.get(), section.c_str(), key.c_str(), *value);
      else if (const auto *value = std::get_if<bool>(&entry.value))
        g_key_file_set_boolean(file.get(), section.c_str(), key.c_str(), *value);
      else if (const auto *values =
                   std::get_if<std::vector<std::string>>(&entry.value)) {
        std::vector<const gchar *> strings;
        strings.reserve(values->size() + 1);
        for (const auto &value : *values) strings.push_back(value.c_str());
        strings.push_back(nullptr);
        g_key_file_set_string_list(file.get(), section.c_str(), key.c_str(),
                                   strings.data(), values->size());
      }
      else {
        add_error(&result, "unsupported connection setting type: " + key);
        return result;
      }
    } else {
      (void)g_key_file_remove_key(file.get(), section.c_str(), key.c_str(), nullptr);
    }
  }
  if (!has_kind_setting || !has_destination) {
    add_error(&result, has_kind_setting ? "connection destination is empty"
                                        : "connection settings do not match the type");
    return result;
  }
  if (kind == "http") {
    const auto connection = http_connection_settings(store);
    if (!connection.validation_errors.empty()) {
      add_error(&result, connection.validation_errors.front());
      return result;
    }
  }
  if (kind == "smb") {
    const auto connection = smb_connection_settings(store);
    if (!connection.validation_errors.empty()) {
      add_error(&result, connection.validation_errors.front());
      return result;
    }
  }
  if (kind == "nfs") {
    const auto connection = nfs_connection_settings(store);
    if (!connection.validation_errors.empty()) {
      add_error(&result, connection.validation_errors.front());
      return result;
    }
  }
  // Keep an empty backend group so the profile explicitly declares its kind.
  if (!g_key_file_has_group(file.get(), kind.c_str())) {
    const auto placeholder = kind == "local" ? "command_line" :
                             kind == "serial" ? "device" :
                             kind == "http" ? "base_url" : "address";
    g_key_file_set_string(file.get(), kind.c_str(), placeholder, "");
    (void)g_key_file_remove_key(file.get(), kind.c_str(), placeholder, nullptr);
  }
  if (!original_path) {
    g_key_file_set_string(file.get(), "general", "type", kind.c_str());
    g_key_file_set_string(file.get(), "general", "name", validation.name.c_str());
    auto id = std::unique_ptr<gchar, decltype(&g_free)>(g_uuid_string_random(), g_free);
    g_key_file_set_string(file.get(), "general", "connection_id", id.get());
  }

  const auto filename = utf8_from_path(target);
  gsize length = 0;
  auto data = std::unique_ptr<gchar, decltype(&g_free)>(
      g_key_file_to_data(file.get(), &length, &error), g_free);
  if (error || !data) {
    add_error(&result, "failed to serialize connection profile: " +
                           std::string(error && error->message ? error->message : "unknown error"));
    g_clear_error(&error);
    return result;
  }
  std::filesystem::create_directories(directory, path_error);
  if (path_error) {
    add_error(&result, "failed to create connection directory: " + path_error.message());
    return result;
  }
  if (!g_file_set_contents_full(filename.c_str(), data.get(),
                                static_cast<gssize>(length),
                                G_FILE_SET_CONTENTS_CONSISTENT, 0600, &error)) {
    add_error(&result, "failed to save connection profile: " +
                           std::string(error && error->message ? error->message : "unknown error"));
    g_clear_error(&error);
    return result;
  }
  result.saved = true;
  result.path = target;
  return result;
}

ConnectionSaveResult save_local_connection_profile(
    const std::filesystem::path &directory,
    const std::optional<std::filesystem::path> &original_path,
    const std::string &name, const SettingsStore &store) {
  return save_connection_profile(directory, original_path, name, "local", store);
}

ConnectionSaveResult save_remote_connection_profile(
    const std::filesystem::path &directory,
    const std::optional<std::filesystem::path> &original_path,
    const std::string &name, const std::string &kind,
    const SettingsStore &store) {
  if (kind == "local") {
    ConnectionSaveResult result;
    add_error(&result, "use local profile save for local settings");
    return result;
  }
  return save_connection_profile(directory, original_path, name, kind, store);
}

} // namespace elder_terms
