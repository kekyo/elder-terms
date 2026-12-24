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
 * Creates an editable connection store with inherited global defaults.
 * @param definitions Settings understood by the connection type.
 * @param global_path Optional global INI. A missing file uses built-in defaults.
 * @return Store with no explicit connection overrides.
 * @throws std::runtime_error if the global file is unreadable or invalid.
 */
ELDER_TERMS_API SettingsStore create_inherited_settings_store(
    const std::vector<SettingDefinition> &definitions, const std::filesystem::path &global_path);

/**
 * Result of saving settings to disk.
 */
struct SettingsSaveResult {
  /** True when the target INI file was written successfully. */
  bool saved = false;
  /** Non-fatal warnings encountered while saving. */
  std::vector<std::string> warnings;
};

/**
 * Saves settings to an INI file.
 *
 * @param store Settings to serialize.
 * @param config_path Target INI path.
 * @returns Save status and warnings.
 *
 * @remarks Only inherited values are omitted. Explicit overrides are saved
 * even when equal to their fallback.
 */
ELDER_TERMS_API SettingsSaveResult
save_settings(const SettingsStore &store,
              const std::filesystem::path &config_path);

} // namespace elder_terms
