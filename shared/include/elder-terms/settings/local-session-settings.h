// elder-terms: A terminal application, inspired by personal computing in the 1990s.
// Copyright (c) Kouji Matsui. (@kekyo@mi.kekyo.net)
// Under MIT.
// https://github.com/kekyo/elder-terms/

#pragma once

#include <filesystem>
#include <string>
#include <vector>

#include <elder-terms/export.h>
#include <elder-terms/settings/settings-store.h>

namespace elder_terms {

/**
 * Settings for the local shell connection backend.
 */
struct LocalShellConnectionSettings {
  /** Parsed process argument vector, or empty to select the user's shell. */
  std::vector<std::string> argv;
  /** TERM value supplied to the local shell or command. */
  std::string terminal_type;
};

/** Outcome of loading a local shell connection file. */
enum class LocalShellSettingsLoadStatus {
  /** A local shell profile was loaded. */
  loaded,
  /** The requested file does not exist. */
  file_missing,
  /** The file could not be read. */
  read_error,
  /** The file is not valid INI syntax. */
  syntax_error,
  /** A local setting or the connection kind has an invalid value. */
  invalid_value,
  /** The file selects a connection kind other than local. */
  connection_kind_mismatch,
};

/** Local shell settings and diagnostics from one connection file. */
struct LocalShellSettingsLoadResult {
  /** Outcome of the load. */
  LocalShellSettingsLoadStatus status = LocalShellSettingsLoadStatus::read_error;
  /** Local settings with inherited fallbacks and file overrides. */
  SettingsStore store;
  /** Parsed command and terminal type when status is loaded. */
  LocalShellConnectionSettings settings;
  /** Validation messages for the file's local settings. */
  std::vector<std::string> warnings;
  /** Explanation of a non-success status. */
  std::string error;
};

/**
 * Returns local shell setting definitions.
 *
 * @returns Setting definitions for the local INI section.
 */
ELDER_TERMS_API std::vector<SettingDefinition>
local_shell_connection_setting_definitions();

/**
 * Returns the setting key for [local] command_line.
 *
 * @returns Setting key for the local startup command line.
 */
ELDER_TERMS_API SettingKey local_command_line_setting_key();

/**
 * Returns the setting key for [local] terminal_type.
 *
 * @returns Setting key for the local child process's TERM value.
 */
ELDER_TERMS_API SettingKey local_terminal_type_setting_key();

/**
 * Checks whether a local startup command line has valid shell-style quoting.
 *
 * @param command_line Candidate command line. A blank value selects the user's
 * shell.
 * @param reason Receives a human-readable validation failure reason.
 * @returns True when the value is blank or can be split into process arguments.
 *
 * @remarks Quoting and backslash escapes are parsed, but variables, wildcards,
 * redirections, and pipelines are not expanded.
 */
ELDER_TERMS_API bool
local_command_line_is_valid(const std::string &command_line,
                            std::string *reason);

/**
 * Extracts local shell connection settings from a store.
 *
 * @param store Source settings store.
 * @returns Typed local shell connection settings.
 */
ELDER_TERMS_API LocalShellConnectionSettings
local_shell_connection_settings(const SettingsStore &store);

/**
 * Creates a new local profile without persisting inherited settings.
 * @param inherited Resolved global and theme settings.
 * @return A store with local keys and no profile overrides.
 */
ELDER_TERMS_API SettingsStore
create_local_shell_profile(const SettingsStore &inherited);

/**
 * Loads a local shell connection over resolved inherited settings.
 *
 * @param path Connection INI file to read.
 * @param inherited Effective global and theme settings. Only local keys are used.
 * @returns Parsed local settings, store and distinct failure status.
 *
 * @remarks An absent [general] type selects local, matching the existing
 * connection default. Any explicit non-local type is rejected.
 */
ELDER_TERMS_API LocalShellSettingsLoadResult
load_local_shell_settings(const std::filesystem::path &path,
                          const SettingsStore &inherited);

} // namespace elder_terms
