// elder-terms: A terminal application, inspired by personal computing in the 1990s.
// Copyright (c) Kouji Matsui. (@kekyo@mi.kekyo.net)
// Under MIT.
// https://github.com/kekyo/elder-terms/

#pragma once

#include <filesystem>
#include <optional>
#include <string>
#include <vector>

#include <elder-terms/settings.h>

#include "connection-catalog.h"

namespace elder_terms {

/**
 * Result of renaming a connection profile.
 */
struct ConnectionRenameResult {
  /** True when the profile has its requested name. */
  bool renamed = false;
  /** Final INI path when renamed. */
  std::filesystem::path path;
  /** Failure diagnostics. */
  std::vector<std::string> warnings;
};

/**
 * Result of deleting a connection profile.
 */
struct ConnectionDeleteResult {
  /** True when the profile was deleted. */
  bool deleted = false;
  /** Failure diagnostics. */
  std::vector<std::string> warnings;
};

/**
 * Result of creating the connection profile supplied on the first launch.
 */
struct InitialConnectionProfileResult {
  /** True when the initial profile was created. */
  bool created = false;
  /** Created INI path, or an empty path when no profile was created. */
  std::filesystem::path path;
  /** Failure diagnostics. */
  std::vector<std::string> warnings;
};

/**
 * Creates the built-in default local-terminal profile on the first launch.
 *
 * @param directory Connection profile directory.
 * @returns Creation status, created path, and diagnostics.
 *
 * @remarks The profile is created only when the directory path does not
 * already exist. An existing directory is left unchanged, even when empty.
 */
InitialConnectionProfileResult create_initial_local_terminal_profile(
    const std::filesystem::path &directory);

/**
 * Checks whether a changed INI only gained a valid connection ID.
 * @param before Contents observed by an open editor, if readable.
 * @param after Contents now on disk, if readable.
 * @returns True only when all other INI data and comments are unchanged.
 * @remarks This lets the launcher retain an unsaved editor draft while it
 * assigns an ID to a legacy profile, including one without a general group.
 */
bool connection_profile_only_gained_id(
    const std::optional<std::string> &before,
    const std::optional<std::string> &after);

/**
 * Loads one connection profile with standard defaults.
 *
 * @param path Persistent INI path.
 * @returns Loaded settings and read status.
 */
SettingsLoadResult load_connection_profile(const std::filesystem::path &path);

/**
 * Atomically saves a new or existing connection profile.
 *
 * @param directory Connection profile directory.
 * @param original_path Existing INI path, or nullopt for a new profile.
 * @param name Proposed connection name.
 * @param store Settings draft to persist.
 * @returns Save status, final path, and diagnostics.
 */
ConnectionSaveResult save_connection_profile(
    const std::filesystem::path &directory,
    const std::optional<std::filesystem::path> &original_path,
    const std::string &name, const SettingsStore &store);

/**
 * Renames a connection profile without rewriting its contents.
 *
 * @param directory Connection profile directory.
 * @param original_path Existing INI path.
 * @param name Proposed connection name.
 * @returns Rename status, final path, and diagnostics.
 */
ConnectionRenameResult rename_connection_profile(
    const std::filesystem::path &directory,
    const std::filesystem::path &original_path, const std::string &name);

/**
 * Deletes a connection profile.
 *
 * @param path Existing INI path.
 * @returns Delete status and diagnostics.
 */
ConnectionDeleteResult
delete_connection_profile(const std::filesystem::path &path);

} // namespace elder_terms
