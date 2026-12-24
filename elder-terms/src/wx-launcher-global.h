// elder-terms: A terminal application, inspired by personal computing in the 1990s.
// Copyright (c) Kouji Matsui. (@kekyo@mi.kekyo.net)
// Under MIT.
// https://github.com/kekyo/elder-terms/

#pragma once

#include <filesystem>
#include <wx/dialog.h>

namespace elder_terms {

/** Edits application settings and connection defaults in global.ini. */
class WxLauncherGlobalDialog final : public wxDialog {
public:
  /** Opens a draft for the supplied global configuration path. */
  WxLauncherGlobalDialog(wxWindow *parent, const std::filesystem::path &path);
};

} // namespace elder_terms
