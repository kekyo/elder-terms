// elder-terms: A terminal application, inspired by personal computing in the 1990s.
// Copyright (c) Kouji Matsui. (@kekyo@mi.kekyo.net)
// Under MIT.
// https://github.com/kekyo/elder-terms/

#include "../src/wx-local-launcher.h"

#include <elder-terms/application-version.h>

#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <string>

#include <gtk/gtk.h>
#include <wx/app.h>
#include <wx/frame.h>
#include <wx/menu.h>
#include <wx/timer.h>
#include <wx/scrolwin.h>

static std::string labels(GtkWidget *widget) {
  if (GTK_IS_LABEL(widget)) return gtk_label_get_text(GTK_LABEL(widget));
  if (!GTK_IS_CONTAINER(widget)) return {};
  GList *children = gtk_container_get_children(GTK_CONTAINER(widget));
  std::string result;
  for (auto *entry = children; entry; entry = entry->next)
    result += labels(GTK_WIDGET(entry->data)) + '\n';
  g_list_free(children);
  return result;
}

class AboutTest final : public wxApp {
  std::filesystem::path root;
  wxFrame *launcher = nullptr;
  wxTimer *timer = nullptr;
  bool requested = false;
  int attempts = 0;

  void finish(const char *message) {
    if (message) std::fprintf(stderr, "%s\n", message);
    std::filesystem::remove_all(root);
    std::exit(message ? 1 : 0);
  }

  void inspect() {
    if (!requested) {
      auto *name = wxWindow::FindWindowByName("connection-name", launcher);
      auto *page = name ? name->GetParent() : nullptr;
      while (page && !dynamic_cast<wxScrolledWindow *>(page)) page = page->GetParent();
      if (!page || !name->HasFocus() || static_cast<wxScrolledWindow *>(page)->GetViewStart().x != 0)
        return finish("Connection name focus must not scroll the labels off the page");
      requested = true;
      wxQueueEvent(launcher, new wxCommandEvent(wxEVT_MENU, wxID_ABOUT));
      return;
    }
    GList *windows = gtk_window_list_toplevels();
    GtkWidget *about = nullptr;
    for (auto *entry = windows; entry && !about; entry = entry->next) {
      auto *widget = GTK_WIDGET(entry->data);
      if (GTK_IS_WINDOW(widget) &&
          g_strcmp0(gtk_window_get_title(GTK_WINDOW(widget)), "About elder-terms") == 0)
        about = widget;
    }
    const auto text = about ? labels(about) : std::string();
    g_list_free(windows);
    if (!about && ++attempts < 50) return;
    if (!about) return finish("Launcher About dialog was not opened");
    const auto version = std::string("Version ") + elder_terms::application_version();
    if (text.find(version) == std::string::npos ||
        text.find("Global shortcuts: X11") == std::string::npos)
      return finish("Launcher About must show the running version and shortcut backend");
    finish(nullptr);
  }

public:
  bool OnInit() override {
    const auto stamp = std::chrono::steady_clock::now().time_since_epoch().count();
    root = std::filesystem::temp_directory_path() /
        ("elder-terms-wx-about-" + std::to_string(stamp));
    std::filesystem::create_directories(root / "connections");
    std::ofstream(root / "global.ini") << "[general]\nopen_application=ctrl+alt+t\n";
    launcher = elder_terms::create_local_launcher(root,
        [](const elder_terms::SettingsStore &) { return true; },
        [](const elder_terms::RemoteConnectionProfile &) { return true; });
    launcher->Show();
    timer = new wxTimer(this);
    Bind(wxEVT_TIMER, [this](wxTimerEvent &) { inspect(); }, timer->GetId());
    timer->Start(100);
    return true;
  }
};

wxIMPLEMENT_APP(AboutTest);
