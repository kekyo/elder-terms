// elder-terms: A terminal application, inspired by personal computing in the 1990s.
// Copyright (c) Kouji Matsui. (@kekyo@mi.kekyo.net)
// Under MIT.
// https://github.com/kekyo/elder-terms/

#include "../../../shared/src/wx-menu-label.h"
#include "wx-transfer-context.h"

namespace elder_terms {

WxTransferPrimaryMenu append_wx_transfer_primary_menu(
    wxMenu &menu, bool remote, bool http, bool selected, bool single) {
  const auto add = [&menu](const wxString &label, bool enabled) {
    auto *item = menu.Append(wxID_ANY, label);
    item->Enable(enabled);
    return item->GetId();
  };
  WxTransferPrimaryMenu actions;
  actions.transfer = add(!remote ? wx_menu_label(_("Send"), 'S') : http ? wx_menu_label(_("Receive as directory"), 'D') : wx_menu_label(_("Receive"), 'C'),
      selected);
  if (remote && http) {
    actions.receive_file = add(wx_menu_label(_("Receive as file"), 'F'), selected);
    actions.expand = add(wx_menu_label(_("Expand as HTML"), 'E'), single);
  }
  return actions;
}

}
