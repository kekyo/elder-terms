// elder-terms: A terminal application, inspired by personal computing in the 1990s.
// Copyright (c) Kouji Matsui. (@kekyo@mi.kekyo.net)
// Under MIT.
// https://github.com/kekyo/elder-terms/

#pragma once

#include "terminal-runtime.h"

namespace elder_terms {

/**
 * Applies the application's opaque gray selection and black selected text.
 * @param view Attached view on its owning UI thread.
 * @return The boxrig status; a failed change preserves the previous style.
 * @remarks Used by the application and its driver after every attachment.
 * Existing color filters and hidden-text attributes still apply.
 */
inline boxrig_ui_status apply_terminal_selection_style(boxrig_ui_view *view) {
  auto selection = boxrig_ui_selection_style_default();
  selection.presentation = BOXRIG_UI_SELECTION_FILL;
  selection.background = {179, 179, 179};
  selection.background_opacity = 255;
  selection.foreground_policy = BOXRIG_UI_SELECTION_FOREGROUND_RGB;
  selection.foreground = {0, 0, 0};
  return boxrig_ui_view_set_selection_style(view, &selection);
}

/**
 * Applies the font specification and scrollback preferences to a boxrig session.
 * @param runtime Live terminal on the UI thread.
 * @param settings Effective profile including any inherited overrides.
 * @param display Font size and scrollback capacity to apply.
 * @param published Last observed size, if a visual zoom was already published.
 * @returns Whether the view and terminal accepted the requested values.
 */
inline bool apply_terminal_font_and_history(TerminalRuntime *runtime, const SettingsStore &settings,
    const TerminalDisplaySettings &display, const std::optional<TerminalDisplaySettings> &published) {
  auto *widget = terminal_runtime_widget(runtime);
  const auto families = terminal_font_families(settings);
  std::vector<boxrig_font_family> native_families;
  for (const auto &family : families.families)
    native_families.push_back({family.data(), family.size(), BOXRIG_FONT_RESOURCE_NONE});
  auto font = boxrig_font_specification_default();
  if (!native_families.empty()) {
    font.families = native_families.data();
    font.family_count = native_families.size();
  }
  font.size_dip = static_cast<float>(display.font_size_dip);
  boxrig_font_specification current_font{};
  auto font_status = boxrig_gtk3_terminal_widget_get_font_specification(widget, &current_font);
  if (font_status != BOXRIG_UI_OK) { g_printerr("Terminal font: %d\n", font_status); return false; }
  // Visual zoom leaves the raw specification unchanged. A settings apply
  // containing the last published size must not restart that zoom sequence,
  // including when another queued step has not yet finished.
  const bool same_size = published ?
      display.font_size_dip == published->font_size_dip : current_font.size_dip == font.size_dip;
  bool same_font = current_font.family_count == font.family_count && same_size &&
      current_font.line_height_adjustment_dip == font.line_height_adjustment_dip && current_font.weight == font.weight &&
      current_font.style == font.style && current_font.stretch == font.stretch && current_font.fallback == font.fallback &&
      current_font.monospace == font.monospace && current_font.feature_count == 0 && current_font.variation_count == 0;
  for (std::size_t index = 0; same_font && index != font.family_count; ++index) {
    const auto &current = current_font.families[index];
    const auto &requested = font.families[index];
    same_font = current.resource_id == requested.resource_id &&
        std::string_view(current.name, current.name_length) == std::string_view(requested.name, requested.name_length);
  }
  // Reapplying an unchanged font invalidates text layout and the selection.
  // Copy policy edits must leave an existing rectangle available for copying.
  if (!same_font) {
    font_status = terminal_runtime_set_font(runtime, font);
    if (font_status != BOXRIG_UI_OK) { g_printerr("Terminal font: %d\n", font_status); return false; }
  }
  auto *core = boxrig_ui_model_terminal(boxrig_ui_view_model(boxrig_gtk3_terminal_widget_view(widget)));
  const auto compression = terminal_scrollback_compression(settings);
  const auto format = compression == TerminalScrollbackCompression::none ? BOXRIG_SCROLLBACK_COMPRESSION_NONE :
      compression == TerminalScrollbackCompression::deflate ? BOXRIG_SCROLLBACK_COMPRESSION_DEFLATE_LEVEL_1 :
      BOXRIG_SCROLLBACK_COMPRESSION_PACKED;
  if (boxrig_terminal_set_scrollback_compression(core, format) != BOXRIG_STATUS_OK) return false;
  if (boxrig_terminal_set_scrollback_capacity(core, display.scrollback_lines) != BOXRIG_STATUS_OK) return false;
  return true;
}

} // namespace elder_terms
