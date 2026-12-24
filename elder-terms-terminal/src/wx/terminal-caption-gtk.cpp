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
  const auto button = [&](const char *icon, const wxString &tip, GCallback clicked) {
    auto *control = gtk_button_new_from_icon_name(icon, GTK_ICON_SIZE_LARGE_TOOLBAR);
    gtk_widget_set_tooltip_text(control, tip.utf8_str());
    gtk_widget_set_focus_on_click(control, FALSE);
    gtk_header_bar_pack_end(GTK_HEADER_BAR(header), control);
    g_signal_connect(control, "clicked", clicked, &frame);
    gtk_widget_show(control);
    return control;
  };
  button("open-menu-symbolic", _("Application"), G_CALLBACK(+[](GtkButton *, gpointer data) {
    request_terminal_menu(*static_cast<wxFrame *>(data), TerminalMenu::application);
  }));
  auto *transfer = button("document-send-symbolic", _("Transfer"), G_CALLBACK(+[](GtkButton *, gpointer data) {
    request_terminal_menu(*static_cast<wxFrame *>(data), TerminalMenu::transfer);
  }));
  gtk_widget_set_no_show_all(transfer, TRUE);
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
    .transfer = [transfer](bool enabled) { gtk_widget_set_visible(transfer, enabled); },
    .compact = [header, provider](bool enabled) {
      set_compact_header_enabled(header, provider, header_style, enabled);
    },
    .receive = [header] { notify_titlebar_receive(header); },
    .bell = [header] { notify_titlebar_bell(header); },
  };
}

}
