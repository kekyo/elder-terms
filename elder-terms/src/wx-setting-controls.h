// elder-terms: A terminal application, inspired by personal computing in the 1990s.
// Copyright (c) Kouji Matsui. (@kekyo@mi.kekyo.net)
// Under MIT.
// https://github.com/kekyo/elder-terms/

#pragma once

#include <elder-terms/settings/settings-store.h>
#include <wx/string.h>

class wxBoxSizer;
class wxTextCtrl;

namespace elder_terms {

/** @param message English UI label. @returns Its entry in the application catalog. */
wxString wx_ui_text(const char *message);

/** @param key Setting identity. @returns Its localized label. */
wxString wx_setting_label(const SettingKey &key);

/**
 * Adds applicable choices, colour and file selectors for an editable setting.
 * @param line Row already containing the text input.
 * @param text Canonical editor for the persisted value.
 * @param definition Setting identity and value type.
 */
void add_wx_setting_controls(wxBoxSizer &line, wxTextCtrl &text,
                             const SettingDefinition &definition);

/** @param text Editor whose value was loaded or reset without a text event. */
void sync_wx_setting_controls(wxTextCtrl &text);

} // namespace elder_terms
