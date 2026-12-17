// elder-terms: A terminal application, inspired by personal computing in the 1990s.
// Copyright (c) Kouji Matsui. (@kekyo@mi.kekyo.net)
// Under MIT.
// https://github.com/kekyo/elder-terms/

#pragma once

#include <array>
#include <elder-terms/settings/terminal-settings.h>

namespace elder_terms {

// Use the same set of actions for registration, conflict checks and layer rollback.
struct TerminalShortcut {
  const char *name;
  const char *default_text;
  std::optional<KeyBinding> TerminalKeyBindings::*binding;

  SettingKey key() const { return make_setting_key("terminal", name); }
  std::string text(const SettingsStore &store) const {
    return setting_string_value_or_default(store, key(), default_text);
  }
};

inline constexpr TerminalShortcut zoom_in_shortcut{"zoom_in_key", "ctrl+equal", &TerminalKeyBindings::zoom_in};
inline constexpr TerminalShortcut zoom_out_shortcut{"zoom_out_key", "ctrl+minus", &TerminalKeyBindings::zoom_out};
inline constexpr TerminalShortcut send_break_shortcut{"send_break_key", "", &TerminalKeyBindings::send_break};
inline constexpr TerminalShortcut undock_shortcut{"undock_key", "ctrl+shift+u", &TerminalKeyBindings::undock};
inline constexpr TerminalShortcut move_tab_up_shortcut{"move_tab_up_key", "ctrl+shift+Page_Up", &TerminalKeyBindings::move_tab_up};
inline constexpr TerminalShortcut move_tab_down_shortcut{"move_tab_down_key", "ctrl+shift+Page_Down", &TerminalKeyBindings::move_tab_down};
inline constexpr TerminalShortcut previous_tab_shortcut{"previous_tab_key", "ctrl+Page_Up", &TerminalKeyBindings::previous_tab};
inline constexpr TerminalShortcut next_tab_shortcut{"next_tab_key", "ctrl+Page_Down", &TerminalKeyBindings::next_tab};
inline constexpr std::array terminal_shortcuts{
    zoom_in_shortcut, zoom_out_shortcut, send_break_shortcut, undock_shortcut,
    move_tab_up_shortcut, move_tab_down_shortcut, previous_tab_shortcut, next_tab_shortcut};

} // namespace elder_terms
