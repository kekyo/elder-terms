// elder-terms: A terminal application, inspired by personal computing in the 1990s.
// Copyright (c) Kouji Matsui. (@kekyo@mi.kekyo.net)
// Under MIT.
// https://github.com/kekyo/elder-terms/

#pragma once

#include <elder-terms/settings/settings-store.h>
#include <functional>
#include <memory>
#include <wx/panel.h>

namespace elder_terms {

/** Edits ordered connection macro or hyperlink actions. */
class WxLauncherRules final : public wxPanel {
  struct Impl;
  std::unique_ptr<Impl> impl;
public:
  /** Creates a rule editor. */
  WxLauncherRules(wxWindow *parent, bool macros, std::function<void()> changed);
  ~WxLauncherRules() override;
  /** Displays the explicit rules from a connection. */
  void load(const SettingsStore &store);
  /** Validates and applies edits to a connection store. */
  bool apply(SettingsStore *store, wxString *reason);
};

} // namespace elder_terms
