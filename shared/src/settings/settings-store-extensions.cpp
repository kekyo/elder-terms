// elder-terms: A terminal application, inspired by personal computing in the 1990s.
// Copyright (c) Kouji Matsui. (@kekyo@mi.kekyo.net)
// Under MIT.
// https://github.com/kekyo/elder-terms/

#include <elder-terms/settings.h>
#include "settings-store-inheritance.h"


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
  apply_settings_fallbacks(store, fallbacks, setting_is_inheritable);
}

} // namespace elder_terms
