// elder-terms: A terminal application, inspired by personal computing in the 1990s.
// Copyright (c) Kouji Matsui. (@kekyo@mi.kekyo.net)
// Under MIT.
// https://github.com/kekyo/elder-terms/

#pragma once

#include <gtk/gtk.h>

namespace elder_terms {

/** Selects a transparency-capable visual before GTK realizes the window. */
inline void select_terminal_window_visual(GtkWidget *window, GdkScreen *, gpointer) {
  if (gtk_widget_get_realized(window)) return;
  if (auto *visual = gdk_screen_get_rgba_visual(gtk_widget_get_screen(window)))
    gtk_widget_set_visual(window, visual);
}

/** @param window Top-level GTK window, before realization. Selects an RGBA visual when available. */
inline void prepare_terminal_background_window(GtkWidget *window) {
  select_terminal_window_visual(window, nullptr, nullptr);
  g_signal_connect(window, "screen-changed", G_CALLBACK(select_terminal_window_visual), nullptr);
  gtk_widget_set_app_paintable(window, TRUE);
  g_signal_connect(window, "draw", G_CALLBACK(+[](GtkWidget *, cairo_t *cr, gpointer) {
    // Replace the previous frame's alpha too when toggling back to transparency.
    cairo_save(cr);
    cairo_set_operator(cr, CAIRO_OPERATOR_CLEAR);
    cairo_paint(cr);
    cairo_restore(cr);
    return FALSE;
  }), nullptr);
}

} // namespace elder_terms
