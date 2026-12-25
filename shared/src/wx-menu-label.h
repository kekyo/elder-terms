// elder-terms: A terminal application, inspired by personal computing in the 1990s.
// Copyright (c) Kouji Matsui. (@kekyo@mi.kekyo.net)
// Under MIT.
// https://github.com/kekyo/elder-terms/

#pragma once

#include <wx/string.h>

namespace elder_terms {

/**
 * Adds a keyboard mnemonic after catalog translation.
 * @param label Translated action name without accelerator markup.
 * @param key Uppercase ASCII access key.
 * @returns Menu text retaining the access key in every display language.
 */
inline wxString wx_menu_label(wxString label, char key) {
  const int position = label.Upper().Find(key);
  if (position == wxNOT_FOUND) return label + " (&" + key + ")";
  label.insert(position, "&");
  return label;
}

} // namespace elder_terms
