// elder-terms: A terminal application, inspired by personal computing in the 1990s.
// Copyright (c) Kouji Matsui. (@kekyo@mi.kekyo.net)
// Under MIT.
// https://github.com/kekyo/elder-terms/

#include "wx-launcher.h"

#include <algorithm>
#include <memory>
#include <gestament/gtk.h>
#include <wx/app.h>
#include <wx/frame.h>
#include <wx/nativewin.h>
#include <wx/sizer.h>

#ifndef __WXGTK3__
#error "The launcher needs a GTK3 build of wxWidgets"
#endif

// GApplication owns command-line forwarding and the GLib event loop.
wxIMPLEMENT_APP_NO_MAIN(wxApp);

namespace elder_terms {

struct WxLauncher {
  wxFrame *frame = nullptr;
  GtkWidget *content = nullptr;
  wxSize initial_size;
  bool first_show = true;

  ~WxLauncher() {
    if (frame) frame->Destroy();
  }
};

bool attach_wx_launcher(LauncherMainWindow &ui, std::function<void()> close) {
  auto host = std::make_unique<WxLauncher>();
  auto *original = GTK_WINDOW(ui.window);
  auto *header = gtk_window_get_titlebar(original);
  host->content = gtk_bin_get_child(GTK_BIN(original));
  if (!host->content || !header) return false;
  gtk_window_get_default_size(original, &host->initial_size.x, &host->initial_size.y);

  auto *frame = new wxFrame(nullptr, wxID_ANY, wxString::FromUTF8(gtk_window_get_title(original)));
  host->frame = frame;
  auto *top = gtk_widget_get_toplevel(frame->GetHandle());
  if (!GTK_IS_WINDOW(top) || gtk_widget_get_realized(top)) return false;

  // GtkBuilder keeps the widgets alive between their old and new parents.
  gtk_window_set_titlebar(original, nullptr);
  gtk_window_set_titlebar(GTK_WINDOW(top), header);
  gtk_container_remove(GTK_CONTAINER(original), host->content);
  auto *native = new wxNativeWindow(frame, wxID_ANY, host->content);
  if (!native->GetHandle()) return false;
  auto *sizer = new wxBoxSizer(wxVERTICAL);
  sizer->Add(native, 1, wxEXPAND);
  frame->SetSizer(sizer);
  frame->Bind(wxEVT_CLOSE_WINDOW, [close = std::move(close)](wxCloseEvent &) { close(); });
  gestament_gtk_assign_accessible_id(top, "main_window");
  gtk_widget_destroy(ui.window);
  ui.window = top;
  ui.wx = host.release();
  return true;
}

void show_wx_launcher(LauncherMainWindow &ui) {
  auto &host = *ui.wx;
  gtk_widget_show_all(host.content);
  GtkRequisition minimum{};
  gtk_widget_get_preferred_size(host.content, &minimum, nullptr);
  host.frame->SetMinClientSize(wxSize(minimum.width, minimum.height));
  if (host.first_show) {
    host.frame->SetClientSize(std::max(host.initial_size.x, minimum.width),
                              std::max(host.initial_size.y, minimum.height));
    host.first_show = false;
  }
  host.frame->Show();
}

void hide_wx_launcher(LauncherMainWindow &ui) {
  ui.wx->frame->Hide();
}

void release_wx_launcher(LauncherMainWindow &ui) {
  delete ui.wx;
  ui.wx = nullptr;
}

}
