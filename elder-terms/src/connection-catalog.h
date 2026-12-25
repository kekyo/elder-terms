// elder-terms: A terminal application, inspired by personal computing in the 1990s.
// Copyright (c) Kouji Matsui. (@kekyo@mi.kekyo.net)
// Under MIT.
// https://github.com/kekyo/elder-terms/

#pragma once

#include <filesystem>
#include <optional>
#include <string>
#include <vector>

#include <elder-terms/settings/settings-store.h>

namespace elder_terms {

/** Identifies one persistent connection INI file. */
struct ConnectionProfile {
  /** User-visible connection name. */
  std::string name;
  /** Persistent INI path. */
  std::filesystem::path path;
};

/** Result of validating and normalizing a connection name. */
struct ConnectionNameValidationResult {
  /** True when the normalized name can be used. */
  bool valid = false;
  /** Connection name with surrounding whitespace removed. */
  std::string name;
  /** Human-readable validation failure. */
  std::string error;
};

/** Result of persisting a connection profile. */
struct ConnectionSaveResult {
  /** True when the profile was persisted completely. */
  bool saved = false;
  /** Final INI path when saved. */
  std::filesystem::path path;
  /** Non-fatal or failure diagnostics. */
  std::vector<std::string> warnings;
};

/**
 * Returns the XDG connection profile directory.
 * @returns `$XDG_CONFIG_HOME/elder-terms/connections`, using GLib's fallback
 * when XDG_CONFIG_HOME is unset.
 */
std::filesystem::path default_connection_directory();

/**
 * Lists regular `.ini` connection profiles in ascending name order.
 * @param directory Connection profile directory.
 * @returns Discovered connection profiles, or an empty list when absent.
 */
std::vector<ConnectionProfile>
list_connection_profiles(const std::filesystem::path &directory);

/**
 * Validates a proposed connection name.
 * @param candidate User-provided connection name.
 * @param profiles Existing profiles checked for collisions.
 * @param current_path Existing profile path allowed to retain its own name.
 * @returns Normalized name and validation status.
 */
ConnectionNameValidationResult validate_connection_name(
    const std::string &candidate,
    const std::vector<ConnectionProfile> &profiles,
    const std::optional<std::filesystem::path> &current_path);

/**
 * Saves a new or existing local connection profile.
 * @param directory Directory containing connection INI files.
 * @param original_path Existing profile path, or nullopt for a new profile.
 * @param name User-visible name used for the INI filename.
 * @param store Local setting draft, including inherited fallback values.
 * @returns Save status, final path and diagnostics.
 * @remarks Other INI groups and unedited keys of an existing local profile
 * remain intact. Changing transport requires a matching general type.
 */
ConnectionSaveResult save_local_connection_profile(
    const std::filesystem::path &directory,
    const std::optional<std::filesystem::path> &original_path,
    const std::string &name, const SettingsStore &store);

/**
 * Saves a remote connection while retaining unedited keys.
 * @param directory Directory containing connection INI files.
 * @param original_path Existing profile path, or nullopt for a new profile.
 * @param name User-visible name used for the INI filename.
 * @param kind Selected remote transport, including standalone SFTP.
 * @param store Draft settings for the selected connection kind.
 * @returns Save status, final path and diagnostics.
 * @remarks Changing transport requires a matching general type in the draft.
 * Unedited keys and unrelated INI groups remain intact.
 */
ConnectionSaveResult save_remote_connection_profile(
    const std::filesystem::path &directory,
    const std::optional<std::filesystem::path> &original_path,
    const std::string &name, const std::string &kind,
    const SettingsStore &store);

/** Saves edited application defaults while retaining unknown INI keys. */
ConnectionSaveResult save_global_settings_profile(
    const std::filesystem::path &path, const SettingsStore &store);

} // namespace elder_terms
