// elder-terms: A terminal application, inspired by personal computing in the 1990s.
// Copyright (c) Kouji Matsui. (@kekyo@mi.kekyo.net)
// Under MIT.
// https://github.com/kekyo/elder-terms/

#pragma once

#include <elder-terms/settings/settings-store.h>
#include <filesystem>
#include <wx/dialog.h>

namespace elder_terms {

/**
 * Collects the editable settings for one connection or the entire catalog.
 * @param kind Connection type, or an empty string for all transports.
 * @return Definitions shared by the connection, theme and global editors.
 */
std::vector<SettingDefinition> launcher_connection_definitions(const std::string &kind);

/** Edits application settings and connection defaults in global.ini. */
class WxLauncherGlobalDialog final : public wxDialog {
public:
  /** Opens a draft for the supplied global configuration path. */
  WxLauncherGlobalDialog(wxWindow *parent, const std::filesystem::path &path);
};

} // namespace elder_terms
