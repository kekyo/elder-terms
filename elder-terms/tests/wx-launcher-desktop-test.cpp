// elder-terms: A terminal application, inspired by personal computing in the 1990s.
// Copyright (c) Kouji Matsui. (@kekyo@mi.kekyo.net)
// Under MIT.
// https://github.com/kekyo/elder-terms/

#include "../src/wx-launcher-desktop.h"

#include <wx/defs.h>
#include <stdexcept>

static void expect(bool value, const char *message) {
  if (!value) throw std::runtime_error(message);
}

int main() {
  const auto default_key = elder_terms::parse_wx_launcher_hotkey("ctrl+alt+t");
  expect(default_key && default_key->key == 'T' &&
             default_key->modifiers == (wxMOD_CONTROL | wxMOD_ALT),
         "saved launcher shortcut should use the native key");
  const auto function_key = elder_terms::parse_wx_launcher_hotkey("Shift-F12");
  expect(function_key && function_key->key == WXK_F12 &&
             function_key->modifiers == wxMOD_SHIFT,
         "function key should be recognized");
  expect(!elder_terms::parse_wx_launcher_hotkey(""), "empty shortcut should disable registration");
  expect(!elder_terms::parse_wx_launcher_hotkey("t"), "global key needs a modifier");
  expect(!elder_terms::parse_wx_launcher_hotkey("ctrl+alt+unknown"),
         "unsupported key should not be offered");
}
