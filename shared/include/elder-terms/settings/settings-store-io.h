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
