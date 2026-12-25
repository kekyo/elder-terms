// elder-terms: A terminal application, inspired by personal computing in the 1990s.
// Copyright (c) Kouji Matsui. (@kekyo@mi.kekyo.net)
// Under MIT.
// https://github.com/kekyo/elder-terms/

#include "../src/wx-launcher-desktop.h"

#include <chrono>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <memory>
#include <string>
#include <vector>

#include <gtk/gtk.h>
#include <wx/app.h>
#include <wx/frame.h>
#include <wx/menu.h>
#include <wx/timer.h>

static GtkWidget *find_item(GtkWidget *widget, const std::string &label) {
  if (GTK_IS_MENU_ITEM(widget)) {
    const auto *actual = gtk_menu_item_get_label(GTK_MENU_ITEM(widget));
    if (actual && label == actual) return widget;
  }
  if (!GTK_IS_CONTAINER(widget)) return nullptr;
  GList *children = gtk_container_get_children(GTK_CONTAINER(widget));
  GtkWidget *found = nullptr;
  for (auto *child = children; child && !found; child = child->next)
    found = find_item(GTK_WIDGET(child->data), label);
  g_list_free(children);
  return found;
}

static GtkWidget *find_item(const std::string &label) {
  GList *windows = gtk_window_list_toplevels();
  GtkWidget *found = nullptr;
  for (auto *entry = windows; entry && !found; entry = entry->next)
    found = find_item(GTK_WIDGET(entry->data), label);
  g_list_free(windows);
  return found;
}

static std::vector<GtkWidget *> submenu_items(GtkWidget *item) {
  auto *menu = gtk_menu_item_get_submenu(GTK_MENU_ITEM(item));
  if (!GTK_IS_MENU(menu)) return {};
  GList *children = gtk_container_get_children(GTK_CONTAINER(menu));
  std::vector<GtkWidget *> result;
  for (auto *child = children; child; child = child->next)
    result.push_back(GTK_WIDGET(child->data));
  g_list_free(children);
  return result;
}

static std::string row_label(GtkWidget *item) {
  auto *box = gtk_bin_get_child(GTK_BIN(item));
  if (!GTK_IS_BOX(box)) return {};
  GList *children = gtk_container_get_children(GTK_CONTAINER(box));
  std::string result;
  for (auto *child = children; child; child = child->next)
    if (GTK_IS_LABEL(child->data)) result = gtk_label_get_text(GTK_LABEL(child->data));
  g_list_free(children);
  return result;
}

static bool row_has_icon(GtkWidget *item) {
  auto *box = gtk_bin_get_child(GTK_BIN(item));
  if (!GTK_IS_BOX(box)) return false;
  GList *children = gtk_container_get_children(GTK_CONTAINER(box));
  bool found = false;
  for (auto *child = children; child; child = child->next)
    if (GTK_IS_IMAGE(child->data) &&
        gtk_image_get_storage_type(GTK_IMAGE(child->data)) != GTK_IMAGE_EMPTY)
      found = true;
  g_list_free(children);
  return found;
}

class TrayTest final : public wxApp {
  std::filesystem::path root;
  wxFrame *launcher = nullptr;
  wxFrame *first = nullptr;
  wxFrame *second = nullptr;
  std::unique_ptr<elder_terms::WxLauncherDesktop> desktop;
  wxTimer *timer = nullptr;
  int ticks = 0;

  void finish(const char *failure) {
    if (failure) std::fprintf(stderr, "%s\n", failure);
    desktop.reset();
    timer->Stop();
    delete timer;
    first->Destroy();
    second->Destroy();
    launcher->Destroy();
    std::filesystem::remove_all(root);
    std::exit(failure ? 1 : 0);
  }

  void inspect() {
    auto *connections = find_item("Connections");
    auto *windows = find_item("Open windows");
    if ((!connections || !windows) && ++ticks < 50) return;
    if (!connections || !windows) return finish("XEmbed tray menus were not created");
    const auto profiles = submenu_items(connections);
    if (profiles.size() != 1 ||
        row_label(profiles[0]) != "Alpha — SSH (ctrl+alt+y)" ||
        !row_has_icon(profiles[0]))
      return finish("Tray connection must show type, shortcut, and icon");
    const auto children = submenu_items(windows);
    if (children.size() != 2 || row_label(children[0]) != "Shell #1" ||
        row_label(children[1]) != "Shell #2")
      return finish("Same-name windows must have distinct tray entries");
    second->Iconize(true);
    gtk_menu_item_activate(GTK_MENU_ITEM(children[1]));
    if (second->IsIconized()) return finish("Second tray entry did not present its window");
    finish(nullptr);
  }

public:
  bool OnInit() override {
    const auto stamp = std::chrono::steady_clock::now().time_since_epoch().count();
    root = std::filesystem::temp_directory_path() /
        ("elder-terms-wx-tray-" + std::to_string(stamp));
    std::filesystem::create_directories(root / "connections");
    std::ofstream(root / "global.ini") << "[general]\nstartup_mode=tray\n";
    std::ofstream(root / "connections" / "Alpha.ini") <<
        "[general]\nname=Alpha\ntype=ssh\nopen_connection=ctrl+alt+y\nicon=default\n";
    launcher = new wxFrame(nullptr, wxID_ANY, "Alpha - elder-terms");
    auto *bar = new wxMenuBar();
    desktop = elder_terms::create_wx_launcher_desktop(*launcher, *bar,
        root / "global.ini", [](const std::filesystem::path &) {});
    launcher->SetMenuBar(bar);
    launcher->Show();
    first = new wxFrame(nullptr, wxID_ANY, "Shell");
    second = new wxFrame(nullptr, wxID_ANY, "Shell");
    first->SetName("elder-terms-terminal");
    second->SetName("elder-terms-terminal");
    first->Show();
    second->Show();
    elder_terms::refresh_wx_launcher_desktop_windows();
    timer = new wxTimer(this);
    Bind(wxEVT_TIMER, [this](wxTimerEvent &) { inspect(); }, timer->GetId());
    timer->Start(100);
    return true;
  }
};

wxIMPLEMENT_APP(TrayTest);
