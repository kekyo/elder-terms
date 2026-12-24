// elder-terms: A terminal application, inspired by personal computing in the 1990s.
// Copyright (c) Kouji Matsui. (@kekyo@mi.kekyo.net)
// Under MIT.
// https://github.com/kekyo/elder-terms/

#include "main-window.h"
#include "wx-launcher.h"
#include <elder-terms/settings-widget.h>
#include <iostream>
#include <string_view>

static void measure(GtkWidget *widget, GtkWidget *root, const char *name) {
  int x = 0, y = 0;
  if (!gtk_widget_get_mapped(widget) ||
      !gtk_widget_translate_coordinates(widget, root, 0, 0, &x, &y))
    g_error("Missing or unmapped widget: %s", name);
  const int width = gtk_widget_get_allocated_width(widget);
  const int height = gtk_widget_get_allocated_height(widget);
  if (!GTK_IS_HEADER_BAR(widget) &&
      (x < 0 || y < 0 || x + width > gtk_widget_get_allocated_width(root) ||
       y + height > gtk_widget_get_allocated_height(root)))
    g_error("Clipped widget: %s", name);
  std::cout << name << ' ' << x << ' ' << y << ' ' << width << ' ' << height << '\n';
}

int main(int argc, char **argv) {
  if (argc != 3) return 2;
  const bool wx = std::string_view(argv[1]) == "wx";
  std::optional<wxInitializer> runtime;
  if (wx) {
    if (!runtime.emplace().IsOk()) return 1;
  } else {
    gtk_init(&argc, &argv);
  }
  auto ui = elder_terms::load_launcher_main_window();
  if (!ui) return 1;
  const auto widget = [&](const char *name) {
    return GTK_WIDGET(gtk_builder_get_object(ui->builder, name));
  };
  auto *settings = elder_terms::create_settings_widget({
      .store = elder_terms::create_default_settings(
          elder_terms::default_terminal_display_settings(12), "elder-terms"),
      .show_actions = false,
      .callbacks = {},
      .ip_scanner_dependencies_factory = {},
  });
  auto *panel = elder_terms::settings_widget_root(settings);
  gtk_container_add(GTK_CONTAINER(ui->settings_container), panel);
  gtk_widget_show_all(panel);
  gtk_stack_set_visible_child(GTK_STACK(ui->details_stack), ui->settings_container);
  if (std::string_view(argv[2]) == "large")
    gtk_window_set_default_size(GTK_WINDOW(ui->window), 1180, 730);

  if (wx) {
    if (!elder_terms::attach_wx_launcher(*ui, [] {})) return 1;
    elder_terms::show_wx_launcher(*ui);
  } else {
    gtk_widget_show_all(ui->window);
  }
  auto *loop = g_main_loop_new(nullptr, FALSE);
  auto *clock = gtk_widget_get_frame_clock(ui->window);
  const auto id = g_signal_connect(clock, "after-paint",
      G_CALLBACK(+[](GdkFrameClock *, gpointer data) {
        g_main_loop_quit(static_cast<GMainLoop *>(data));
      }), loop);
  gtk_widget_queue_draw(ui->window);
  g_main_loop_run(loop);
  g_signal_handler_disconnect(clock, id);
  g_main_loop_unref(loop);

  auto *root = widget("root_box");
  for (auto name : {"header_bar", "root_box", "split_pane", "connection_panel",
                    "connection_list", "details_stack", "settings_container",
                    "action_row", "new_button", "apply_button", "connect_button"})
    measure(widget(name), root, name);
  auto *children = gtk_container_get_children(GTK_CONTAINER(panel));
  auto *notebook = GTK_WIDGET(children->data);
  g_list_free(children);
  if (!GTK_IS_NOTEBOOK(notebook)) return 1;
  measure(notebook, root, "notebook");
  int visible = 0;
  for (int i = 0; i < gtk_notebook_get_n_pages(GTK_NOTEBOOK(notebook)); ++i)
    visible += gtk_widget_get_visible(gtk_notebook_get_nth_page(GTK_NOTEBOOK(notebook), i));
  if (visible != 8) return 1;

  elder_terms::destroy_settings_widget(settings);
  if (!wx) gtk_widget_destroy(ui->window);
  elder_terms::destroy_launcher_main_window(&*ui);
}
