// elder-terms: A terminal application, inspired by personal computing in the 1990s.
// Copyright (c) Kouji Matsui. (@kekyo@mi.kekyo.net)
// Under MIT.
// https://github.com/kekyo/elder-terms/

#include "../../src/file-transfer/wx-transfer-context.h"

#include <cstdio>
#include <cstdlib>
#include <wx/app.h>

static void require(bool ok, const char *message) {
  if (!ok) { std::fprintf(stderr, "%s\n", message); std::exit(1); }
}

class ContextTest final : public wxApp {
public:
  bool OnInit() override {
    wxMenu local;
    const auto send = elder_terms::append_wx_transfer_primary_menu(local, false, false, true, true);
    require(send.transfer != wxID_NONE && local.FindItem(send.transfer)->GetItemLabelText() == "Send" &&
        send.receive_file == wxID_NONE && send.expand == wxID_NONE,
        "Local context menu needs Send");
    wxMenu remote;
    const auto receive = elder_terms::append_wx_transfer_primary_menu(remote, true, false, true, true);
    require(receive.transfer != wxID_NONE && remote.FindItem(receive.transfer)->GetItemLabelText() == "Receive",
        "Remote context menu needs Receive");
    wxMenu http;
    const auto web = elder_terms::append_wx_transfer_primary_menu(http, true, true, true, true);
    require(http.FindItem(web.transfer)->GetItemLabelText() == "Receive as directory" &&
        http.FindItem(web.receive_file)->GetItemLabelText() == "Receive as file" &&
        http.FindItem(web.expand)->GetItemLabelText() == "Expand as HTML",
        "HTTP context menu needs both receive modes and HTML expansion");
    wxMenu empty;
    const auto unavailable = elder_terms::append_wx_transfer_primary_menu(empty, true, true, false, false);
    require(!empty.FindItem(unavailable.transfer)->IsEnabled() &&
        !empty.FindItem(unavailable.receive_file)->IsEnabled() &&
        !empty.FindItem(unavailable.expand)->IsEnabled(),
        "Transfer actions must be disabled without a selected item");
    std::exit(0);
  }
};

wxIMPLEMENT_APP(ContextTest);
