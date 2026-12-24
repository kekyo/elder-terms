// elder-terms: A terminal application, inspired by personal computing in the 1990s.
// Copyright (c) Kouji Matsui. (@kekyo@mi.kekyo.net)
// Under MIT.
// https://github.com/kekyo/elder-terms/

#include <elder-terms/settings.h>

#include <algorithm>

namespace elder_terms {

std::vector<HyperlinkActionRule>
effective_hyperlink_action_rules(const SettingsStore &store) {
  if (!store.hyperlink_actions_enabled) {
    return {};
  }
  return store.hyperlink_rules.empty() ? default_hyperlink_action_rules()
                                       : store.hyperlink_rules;
}

void rebase_settings_store_fallbacks(SettingsStore *store,
                                     const SettingsStore &fallbacks) {
  for (SettingEntry &entry : store->entries) {
    if (!setting_is_inheritable(entry.definition.key)) {
      continue;
    }

    const auto iterator = std::find_if(fallbacks.entries.begin(), fallbacks.entries.end(),
        [&entry](const SettingEntry &candidate) {
          return candidate.definition.key.section == entry.definition.key.section &&
                 candidate.definition.key.name == entry.definition.key.name;
        });
    if (iterator == fallbacks.entries.end() ||
        iterator->value.index() != entry.definition.default_value.index()) {
      continue;
    }

    const auto &fallback_entry = *iterator;
    const bool has_override = entry.loaded;
    const bool was_dirty = entry.dirty;
    entry.fallback_value = fallback_entry.value;
    entry.fallback_validation_error = fallback_entry.validation_error;
    entry.fallback_invalid_raw_value = fallback_entry.invalid_raw_value;
    entry.fallback_source = fallback_entry.loaded
        ? SettingValueSource::global : fallback_entry.fallback_source;
    entry.fallback_theme_id = fallback_entry.fallback_theme_id;
    entry.fallback_theme_name = fallback_entry.fallback_theme_name;
    if (!has_override) {
      entry.value = entry.fallback_value;
      entry.validation_error = entry.fallback_validation_error;
      entry.invalid_raw_value = entry.fallback_invalid_raw_value;
    }
    entry.dirty = was_dirty;
  }
}

} // namespace elder_terms
