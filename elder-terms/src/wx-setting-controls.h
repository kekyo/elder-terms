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

/** @param key Stored setting. @returns Section of the connection editor that owns it. */
std::string wx_setting_page(const SettingKey &key);

/**
 * Enumerates settings in the same order in connection, default and theme editors.
 * @param store Owner of the returned entries. Its entry list must remain unchanged.
 * @returns Non-owning pointers in presentation order.
 */
std::vector<const SettingEntry *> wx_editor_entries(const SettingsStore &store);

/** @param value Effective or inherited value. @returns Text for the corresponding editor. */
std::string wx_setting_text(const SettingValue &value);

/**
 * Parses and validates one draft field without accepting partial numbers.
 * @param store Destination draft.
 * @param key Setting with an existing typed definition.
 * @param text Current contents of the editor.
 * @returns Whether the setting accepted the complete value.
 */
bool set_wx_setting_text(SettingsStore *store, const SettingKey &key, const std::string &text);

/**
 * Checks related fields using the same service settings as the GTK editor.
 * @param store Draft including all pending edits.
 * @param kind Selected connection type, empty for the global defaults.
 * @returns Problems associated with their editable settings.
 */
std::vector<SettingValidationIssue> wx_setting_issues(const SettingsStore &store, const std::string &kind);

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

/**
 * Refreshes companion controls after a text change.
 * @param text Canonical editor.
 * @param loaded True after loading or reverting the draft, false during manual input.
 */
void sync_wx_setting_controls(wxTextCtrl &text, bool loaded = true);

/**
 * Applies the protocol's availability to the row, including custom value editors.
 * @param text Canonical editor.
 * @param active Whether the row is applicable to this connection.
 */
void enable_wx_setting_row(wxTextCtrl &text, bool active);

/** @param text Canonical editor. @returns False for an empty custom file or cipher list. */
bool wx_setting_input_complete(const wxTextCtrl &text);

} // namespace elder_terms
