// elder-terms: A terminal application, inspired by personal computing in the 1990s.
// Copyright (c) Kouji Matsui. (@kekyo@mi.kekyo.net)
// Under MIT.
// https://github.com/kekyo/elder-terms/

#pragma once

#include <elder-terms/settings/settings-store.h>

#include <algorithm>

namespace elder_terms {

static void apply_settings_fallbacks(SettingsStore *store,
                                     const SettingsStore &fallbacks,
                                     bool (*include)(const SettingKey &)) {
  for (SettingEntry &entry : store->entries) {
    if (include != nullptr && !include(entry.definition.key)) continue;

    const auto found = std::find_if(fallbacks.entries.begin(), fallbacks.entries.end(),
        [&entry](const SettingEntry &candidate) {
          return candidate.definition.key.section == entry.definition.key.section &&
                 candidate.definition.key.name == entry.definition.key.name;
        });
    if (found == fallbacks.entries.end() ||
        found->value.index() != entry.definition.default_value.index()) continue;

    const bool has_override = entry.loaded;
    const bool was_dirty = entry.dirty;
    entry.fallback_value = found->value;
    entry.fallback_validation_error = found->validation_error;
    entry.fallback_invalid_raw_value = found->invalid_raw_value;
    entry.fallback_source = found->loaded
        ? SettingValueSource::global : found->fallback_source;
    entry.fallback_theme_id = found->fallback_theme_id;
    entry.fallback_theme_name = found->fallback_theme_name;
    if (!has_override) {
      entry.value = entry.fallback_value;
      entry.validation_error = entry.fallback_validation_error;
      entry.invalid_raw_value = entry.fallback_invalid_raw_value;
    }
    entry.dirty = was_dirty;
  }
}

} // namespace elder_terms
