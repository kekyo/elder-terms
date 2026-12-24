// elder-terms: A terminal application, inspired by personal computing in the 1990s.
// Copyright (c) Kouji Matsui. (@kekyo@mi.kekyo.net)
// Under MIT.
// https://github.com/kekyo/elder-terms/

#include "terminal-caption.h"
#include "../../../shared/src/connection-runtime/compact-header.h"
#include "../../../shared/src/connection-runtime/titlebar-effects.h"
#include <wx/frame.h>

namespace elder_terms {

static constexpr const char *header_style = "elder-terms-wx-header";

TerminalCaption create_terminal_caption(wxFrame &frame) {
  auto *window = GTK_WINDOW(frame.GetHandle());
  auto *header = gtk_header_bar_new();
  gtk_header_bar_set_has_subtitle(GTK_HEADER_BAR(header), FALSE);
  gtk_header_bar_set_show_close_button(GTK_HEADER_BAR(header), TRUE);
  gtk_window_set_titlebar(window, header);
  auto *provider = create_compact_header_provider(header, header_style);
  g_signal_connect(header, "destroy", G_CALLBACK(+[](GtkWidget *widget, gpointer data) {
    gtk_style_context_remove_provider_for_screen(gtk_widget_get_screen(widget),
                                                 GTK_STYLE_PROVIDER(data));
    g_object_unref(data);
  }), provider);
  install_titlebar_effects(header);
  gtk_widget_show(header);
  return {
    .compact = [header, provider](bool enabled) {
      set_compact_header_enabled(header, provider, header_style, enabled);
    },
    .receive = [header] { notify_titlebar_receive(header); },
    .bell = [header] { notify_titlebar_bell(header); },
  };
}

}
