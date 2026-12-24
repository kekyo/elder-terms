// elder-terms: A terminal application, inspired by personal computing in the 1990s.
// Copyright (c) Kouji Matsui. (@kekyo@mi.kekyo.net)
// Under MIT.
// https://github.com/kekyo/elder-terms/

#pragma once

#include <elder-terms/settings/settings-store.h>

namespace elder_terms {

#if (defined(__GNUC__) || defined(__clang__)) && !defined(_WIN32)
#define ELDER_TERMS_SETTINGS_INTERNAL __attribute__((visibility("hidden")))
#else
#define ELDER_TERMS_SETTINGS_INTERNAL
#endif

ELDER_TERMS_SETTINGS_INTERNAL void set_key_file_value(GKeyFile *key_file, const SettingEntry &entry);
ELDER_TERMS_SETTINGS_INTERNAL void set_key_file_macro_rule(GKeyFile *key_file, const MacroRule &rule);
ELDER_TERMS_SETTINGS_INTERNAL void set_key_file_hyperlink_rule(GKeyFile *key_file, const HyperlinkActionRule &rule);

#undef ELDER_TERMS_SETTINGS_INTERNAL

} // namespace elder_terms
