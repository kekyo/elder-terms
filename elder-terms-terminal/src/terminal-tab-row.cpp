// elder-terms: A terminal application, inspired by personal computing in the 1990s.
// Copyright (c) Kouji Matsui. (@kekyo@mi.kekyo.net)
// Under MIT.

#include "terminal-tab-row.h"
#include "terminal-tab-caption.h"
#include "../../shared/src/connection-runtime/titlebar-effects.h"
#include "../../shared/src/connection-runtime/widget-background.h"
#include <elder-terms/terminal-color-filter.h>
#define GETTEXT_PACKAGE "elder-terms"
#include <glib/gi18n-lib.h>

namespace elder_terms {

struct TabPalette {
  MainWindow &page;
  GtkWidget *close;
  GtkWidget *tooltip_label = GTK_WIDGET(g_object_ref_sink(gtk_label_new(nullptr)));
  GtkCssProvider *provider = gtk_css_provider_new();
  int last_color = -1;
  ~TabPalette() { g_object_unref(tooltip_label); g_object_unref(provider); }
};

static int packed(RgbColor color) {
  return color.red << 16 | color.green << 8 | color.blue;
}

static void update_palette(GtkWidget *row) {
  auto &palette = *static_cast<TabPalette *>(g_object_get_data(G_OBJECT(row), "tab-palette"));
  auto base = palette.page.colors.exterior_background;
  if (!base) base = sample_titlebar_background(palette.page.header_bar);
  if (!base || palette.last_color == packed(*base)) return;
  palette.last_color = packed(*base);
  const auto lch = srgb_to_oklch(*base);
  const auto idle = oklch_to_srgb({lch.lightness * .87, lch.chroma * .68, lch.hue});
  const auto selected = oklch_to_srgb({lch.lightness * .94, lch.chroma * .85, lch.hue});
  const auto hover = oklch_to_srgb({lch.lightness, lch.chroma * .85, lch.hue});
  auto *css = g_strdup_printf(
      "row.terminal-tab { background-color:#%06x; color:#%06x; }"
      "row.terminal-tab:selected { background-color:#%06x; color:#%06x; }"
      "row.terminal-tab.pointer-hover, tooltip.background, tooltip.background * "
      "{ background-color:#%06x; color:#%06x; }",
      packed(idle), packed(contrasting_foreground(idle)),
      packed(selected), packed(contrasting_foreground(selected)),
      packed(hover), packed(contrasting_foreground(hover)));
  gtk_css_provider_load_from_data(palette.provider, css, -1, nullptr);
  g_free(css);
}

void update_terminal_tab_colors(MainWindow &page) {
  if (page.tab_row) update_palette(page.tab_row);
}

static void set_tab_hover(GtkWidget *button, bool hovered) {
  auto *line = gtk_widget_get_parent(button);
  auto *style = gtk_widget_get_style_context(gtk_widget_get_parent(line));
  if (hovered) gtk_style_context_add_class(style, "pointer-hover");
  else gtk_style_context_remove_class(style, "pointer-hover");
  // Keep Close available to the first pointer press, even before the row is redrawn.
  gtk_widget_set_can_focus(button, hovered);
  gtk_widget_set_opacity(button, hovered ? 1 : 0);
  int width = 0;
  gtk_widget_get_preferred_width(button, nullptr, &width);
  auto *pick = gtk_bin_get_child(GTK_BIN(line));
  gtk_widget_set_margin_end(gtk_bin_get_child(GTK_BIN(pick)), hovered ? width : 0);
}

static void bind_tab_tooltips(GtkWidget *pick, TabPalette *palette) {
  auto *label = palette->tooltip_label;
  gtk_label_set_line_wrap(GTK_LABEL(label), TRUE);
  gtk_label_set_max_width_chars(GTK_LABEL(label), 70);
  // GTK reuses its tooltip window. Scope the row palette to the time this
  // label is inside it, so ordinary tooltips retain their own theme.
  g_signal_connect_object(label, "hierarchy-changed", G_CALLBACK(+[](
      GtkWidget *content, GtkWidget *previous, GtkCssProvider *palette) {
    if (previous) remove_widget_tree_background_provider(previous, palette);
    auto *popup = gtk_widget_get_toplevel(content);
    if (GTK_IS_WINDOW(popup))
      add_widget_tree_background_provider_at_priority(popup, palette, GTK_STYLE_PROVIDER_PRIORITY_APPLICATION + 3);
  }), palette->provider, static_cast<GConnectFlags>(0));
  const auto query = +[](GtkWidget *button, int x, int y, gboolean keyboard, GtkTooltip *tooltip, gpointer data) -> gboolean {
    auto &tab = *static_cast<TabPalette *>(data);
    // GTK can query the full-width title button beneath the Close overlay.
    int cx, cy;
    if (!keyboard && gtk_widget_translate_coordinates(button, tab.close, x, y, &cx, &cy) &&
        cx >= 0 && cx < gtk_widget_get_allocated_width(tab.close) &&
        cy >= 0 && cy < gtk_widget_get_allocated_height(tab.close))
      button = tab.close;
    auto *text = gtk_widget_get_tooltip_text(button);
    gtk_label_set_text(GTK_LABEL(tab.tooltip_label), text);
    g_free(text);
    gtk_tooltip_set_custom(tooltip, tab.tooltip_label);
    return TRUE;
  };
  g_signal_connect(pick, "query-tooltip", G_CALLBACK(query), palette);
  g_signal_connect(palette->close, "query-tooltip", G_CALLBACK(query), palette);
}

TerminalTabRow create_terminal_tab_row(MainWindow &page) {
  auto *row = gtk_list_box_row_new();
  auto *line = gtk_overlay_new();
  auto *pick = gtk_button_new();
  auto *caption = create_terminal_tab_caption(page.header_title_label);
  g_object_bind_property(page.header_title_label, "label", pick, "tooltip-text", G_BINDING_SYNC_CREATE);
  auto *contents = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 5);
  auto *icon = gtk_image_new();
  g_object_bind_property(page.header_connection_icon, "surface", icon, "surface", G_BINDING_SYNC_CREATE);
  gtk_box_pack_start(GTK_BOX(contents), icon, FALSE, FALSE, 0);
  gtk_box_pack_start(GTK_BOX(contents), caption, TRUE, TRUE, 0);
  gtk_container_add(GTK_CONTAINER(pick), contents);
  auto *close = gtk_button_new_from_icon_name("window-close-symbolic", GTK_ICON_SIZE_MENU);
  gtk_widget_set_tooltip_text(close, _("Close"));
  gtk_widget_set_halign(close, GTK_ALIGN_END);
  gtk_widget_set_opacity(close, 0);
  gtk_widget_set_can_focus(close, FALSE);
  gtk_container_add(GTK_CONTAINER(line), pick);
  gtk_overlay_add_overlay(GTK_OVERLAY(line), close);
  gtk_container_add(GTK_CONTAINER(row), line);
  gtk_style_context_add_class(gtk_widget_get_style_context(row), "terminal-tab");
  // Capture crossings on both buttons. The list box can keep another row
  // prelit when the pointer moves directly between their overlay windows.
  auto *motion = gtk_event_controller_motion_new(row);
  gtk_event_controller_set_propagation_phase(motion, GTK_PHASE_CAPTURE);
  g_object_set_data_full(G_OBJECT(row), "tab-motion", motion, g_object_unref);
  g_signal_connect(motion, "enter", G_CALLBACK(+[](GtkEventControllerMotion *, double, double, gpointer data) {
    set_tab_hover(GTK_WIDGET(data), true);
  }), close);
  g_signal_connect(motion, "leave", G_CALLBACK(+[](GtkEventControllerMotion *, gpointer data) {
    set_tab_hover(GTK_WIDGET(data), false);
  }), close);
  auto *palette = new TabPalette{page, close};
  bind_tab_tooltips(pick, palette);
  g_object_set_data_full(G_OBJECT(row), "tab-palette", palette,
      +[](gpointer data) { delete static_cast<TabPalette *>(data); });
  gtk_style_context_add_provider(gtk_widget_get_style_context(row), GTK_STYLE_PROVIDER(palette->provider),
      GTK_STYLE_PROVIDER_PRIORITY_APPLICATION + 1);
  g_signal_connect_object(page.header_bar, "style-updated", G_CALLBACK(update_palette), row, G_CONNECT_SWAPPED);
  g_signal_connect(row, "map", G_CALLBACK(+[](GtkWidget *row, gpointer) { update_palette(row); }), nullptr);
  page.tab_row = row;
  update_palette(row);
  share_titlebar_effects_with_tab(page.header_bar, row);
  return {row, pick, close};
}
}
