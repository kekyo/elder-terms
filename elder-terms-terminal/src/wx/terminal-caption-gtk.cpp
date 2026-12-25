// elder-terms: A terminal application, inspired by personal computing in the 1990s.
// Copyright (c) Kouji Matsui. (@kekyo@mi.kekyo.net)
// Under MIT.
// https://github.com/kekyo/elder-terms/

#include "terminal-caption.h"
#include "terminal-host.h"
#include "../terminal-background-window.h"
#include "../../../shared/src/connection-runtime/widget-background.h"
#include <elder-terms/connection-icon-image.h>
#include "../../../shared/src/connection-runtime/compact-header.h"
#include "../../../shared/src/connection-runtime/titlebar-effects.h"
#include <wx/frame.h>

namespace elder_terms {

static constexpr const char *header_style = "elder-terms-wx-header";

static void restore_decoration_layout(GtkWidget *window, gpointer header) {
  // The connection image and menu are supplied explicitly. Retain the
  // desktop's placement of the remaining window controls on either side.
  gchar *layout = nullptr;
  g_object_get(gtk_widget_get_settings(GTK_WIDGET(window)), "gtk-decoration-layout", &layout, nullptr);
  if (layout) {
    std::string controls;
    const std::string original(layout);
    for (size_t offset = 0; offset < original.size();) {
      const auto end = original.find_first_of(",:", offset);
      const auto name = original.substr(offset, end - offset);
      if (!name.empty() && name != "icon" && name != "menu") {
        if (!controls.empty() && controls.back() != ':') controls += ',';
        controls += name;
      }
      if (end == std::string::npos) break;
      if (original[end] == ':') controls += ':';
      offset = end + 1;
    }
    gtk_header_bar_set_decoration_layout(GTK_HEADER_BAR(header), controls.c_str());
    g_free(layout);
  }
}

static TerminalCaption create_caption(wxFrame &frame, bool terminal) {
  auto *window = GTK_WINDOW(frame.GetHandle());
  prepare_terminal_background_window(GTK_WIDGET(window));
  auto *header = gtk_header_bar_new();
  auto *icon = gtk_image_new();
  gtk_header_bar_pack_start(GTK_HEADER_BAR(header), icon);
  gtk_widget_show(icon);
  // wxGTK sets its own decoration layout during realization.
  g_signal_connect_after(window, "map", G_CALLBACK(restore_decoration_layout), header);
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
  GtkWidget *transfer = nullptr;
  if (terminal) {
    button("open-menu-symbolic", _("Application"), G_CALLBACK(+[](GtkButton *, gpointer data) {
      request_terminal_menu(*static_cast<wxFrame *>(data), TerminalMenu::application);
    }));
    transfer = button("document-send-symbolic", _("Transfer"), G_CALLBACK(+[](GtkButton *, gpointer data) {
      request_terminal_menu(*static_cast<wxFrame *>(data), TerminalMenu::transfer);
    }));
    gtk_widget_set_no_show_all(transfer, TRUE);
  }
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
    .transfer = [transfer](bool enabled) { if (transfer) gtk_widget_set_visible(transfer, enabled); },
    .compact = [header, provider](bool enabled) {
      set_compact_header_enabled(header, provider, header_style, enabled);
    },
    .receive = [header] { notify_titlebar_receive(header); },
    .bell = [header] { notify_titlebar_bell(header); },
    .apply = [window, header, icon, background = std::shared_ptr<GtkCssProvider>()](
                 const TerminalFrameSettings &settings) mutable {
      set_connection_window_icon(window, GTK_IMAGE(icon), settings.icon, 24);
      set_titlebar_effect_strengths(header, settings.effects.bell, settings.effects.receive);
      auto *style = gtk_widget_get_style_context(header);
      if (background) gtk_style_context_remove_provider(style, GTK_STYLE_PROVIDER(background.get()));
      background.reset();
      if (const auto &color = settings.colors.exterior_background) {
        background.reset(create_widget_background_provider(*color, "terminal title bar"), g_object_unref);
        if (background) gtk_style_context_add_provider(style, GTK_STYLE_PROVIDER(background.get()),
                                                       GTK_STYLE_PROVIDER_PRIORITY_APPLICATION + 2);
      }
    },
  };
}

TerminalCaption create_terminal_caption(wxFrame &frame) {
  return create_caption(frame, true);
}

TerminalCaption create_file_caption(wxFrame &frame) {
  return create_caption(frame, false);
}

}
