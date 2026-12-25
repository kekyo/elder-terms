// elder-terms: A terminal application, inspired by personal computing in the 1990s.
// Copyright (c) Kouji Matsui. (@kekyo@mi.kekyo.net)
// Under MIT.
// https://github.com/kekyo/elder-terms/

#include "../src/wx-address-chooser.h"
#include <wx/app.h>
#include <wx/frame.h>
#include <wx/gauge.h>
#include <wx/listctrl.h>

class ChooserTest final : public wxApp {
public:
  bool OnInit() override {
    auto *frame = new wxFrame(nullptr, wxID_ANY, "Connection");
    for (int row : {0, 1}) {
      elder_terms::WxAddressChooser dialog(*frame);
      auto callbacks = dialog.callbacks();
      // Only synthetic results are used. A later name must update the same row.
      callbacks.entry_changed({"192.0.2.1", "", {}});
      callbacks.entry_changed({"192.0.2.2", "", {}});
      callbacks.entry_changed({"192.0.2.1", "example.test", {}});
      callbacks.progress_changed({1, 2, 0});
      auto *list = dynamic_cast<wxListCtrl *>(dialog.FindWindowByName("discovered-hosts", &dialog));
      auto *progress = dynamic_cast<wxGauge *>(dialog.FindWindowByName("address-progress", &dialog));
      if (!list || list->GetItemCount() != 2 || !progress || progress->GetValue() != 50) return false;
      callbacks.completed();
      if (progress->GetValue() != 100) return false;
      CallAfter([list, row] {
        wxListEvent activate(wxEVT_LIST_ITEM_ACTIVATED, list->GetId());
        activate.SetIndex(row);
        activate.SetEventObject(list);
        list->GetEventHandler()->ProcessEvent(activate);
      });
      if (dialog.ShowModal() != wxID_OK ||
          dialog.selected_address() != (row ? "192.0.2.2" : "example.test")) return false;
    }
    frame->Destroy();
    return true;
  }
};

wxIMPLEMENT_APP(ChooserTest);
