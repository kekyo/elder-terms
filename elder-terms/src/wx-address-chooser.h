// elder-terms: A terminal application, inspired by personal computing in the 1990s.
// Copyright (c) Kouji Matsui. (@kekyo@mi.kekyo.net)
// Under MIT.
// https://github.com/kekyo/elder-terms/
#pragma once

#include <elder-terms/ip-scanner.h>
#include <wx/dialog.h>

class wxListCtrl;
class wxGauge;
class wxStaticText;
class wxTextCtrl;

namespace elder_terms {

/** Presents connection candidates from the existing local discovery service. */
class WxAddressChooser final : public wxDialog {
  wxListCtrl *list;
  wxGauge *progress;
  wxStaticText *state;
  wxString choice;

public:
  /** @param parent Owner of the connection being edited. */
  explicit WxAddressChooser(wxWindow &parent);

  /** @returns UI callbacks that become inert after the dialog closes. */
  IpScannerCallbacks callbacks();

  /** @param reason Diagnostic returned by the service. */
  void failed(const std::string &reason);

  /** @returns The selected host name, or its numeric address if unnamed. */
  wxString selected_address() const { return choice; }
};

/**
 * Opens a chooser and copies the activated row to the draft.
 * @param address Address field belonging to the active connection.
 */
void choose_wx_address(wxTextCtrl &address);

}
