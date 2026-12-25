// elder-terms: A terminal application, inspired by personal computing in the 1990s.
// Copyright (c) Kouji Matsui. (@kekyo@mi.kekyo.net)
// Under MIT.
// https://github.com/kekyo/elder-terms/

#pragma once

#include <wx/menu.h>

namespace elder_terms {

/** Menu command IDs for the file copy and HTTP resource actions. */
struct WxTransferPrimaryMenu {
  int transfer = wxID_NONE; /**< Send, Receive, or Receive as directory. */
  int receive_file = wxID_NONE; /**< HTTP response saved without HTML expansion. */
  int expand = wxID_NONE; /**< Open an HTTP response as a directory listing. */
};

/**
 * Appends file copy commands appropriate to the selected pane.
 * @param menu Target context menu.
 * @param remote Whether this is the remote file pane.
 * @param http Whether the remote pane is an HTTP resource browser.
 * @param selected Whether at least one item is selected.
 * @param single Whether exactly one item is selected.
 * @returns IDs used to dispatch the selected command.
 */
WxTransferPrimaryMenu append_wx_transfer_primary_menu(
    wxMenu &menu, bool remote, bool http, bool selected, bool single);

}
