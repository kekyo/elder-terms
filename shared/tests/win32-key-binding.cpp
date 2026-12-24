// elder-terms: A terminal application, inspired by personal computing in the 1990s.
// Copyright (c) Kouji Matsui. (@kekyo@mi.kekyo.net)
// Under MIT.
// https://github.com/kekyo/elder-terms/

#include <elder-terms/key-binding.h>

#include <cstdio>
#include <string>

static bool expect(bool condition, const char *message) {
  if (!condition) std::fprintf(stderr, "%s\n", message);
  return condition;
}

int main() {
  using namespace elder_terms;
  const auto zoom = parse_key_binding("ctrl+equal");
  const auto page = parse_key_binding("Ctrl+Shift+Page_Up");
  const auto letter = parse_key_binding("CTRL+a");
  const auto uppercase = parse_key_binding("ctrl+A");
  const auto disabled = parse_key_binding("");
  std::string reason;
  return expect(zoom.binding.has_value() && zoom.error.empty(), "zoom shortcut") &&
         expect(page.binding.has_value() && page.error.empty(), "page shortcut") &&
         expect(letter.binding.has_value() && uppercase.binding.has_value() &&
                key_bindings_equal(*letter.binding, *uppercase.binding),
                "case insensitive letter") &&
         expect(!disabled.binding.has_value() && disabled.error.empty(),
                "empty shortcut") &&
         expect(!parse_key_binding("ctrl+ctrl+a").error.empty(),
                "duplicate modifier") &&
         expect(!parse_key_binding("ctrl+unknown-key").error.empty(),
                "unknown key") &&
         expect(!global_hotkey_text_is_valid("a", &reason) && !reason.empty(),
                "desktop shortcut requires modifier") ? 0 : 1;
}
