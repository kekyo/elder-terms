// elder-terms: A terminal application, inspired by personal computing in the 1990s.
// Copyright (c) Kouji Matsui. (@kekyo@mi.kekyo.net)
// Under MIT.
// https://github.com/kekyo/elder-terms/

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
  actions.transfer = add(!remote ? _("&Send") : http ? _("Receive as &directory") : _("&Receive"),
      selected);
  if (remote && http) {
    actions.receive_file = add(_("Receive as &file"), selected);
    actions.expand = add(_("&Expand as HTML"), single);
  }
  return actions;
}

}
