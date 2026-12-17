// elder-terms: A terminal application, inspired by personal computing in the 1990s.
// Copyright (c) Kouji Matsui. (@kekyo@mi.kekyo.net)
// Under MIT.
// https://github.com/kekyo/elder-terms/

#include "file-transfer-window.h"
#include "activity-file-client.h"
#include "../../../shared/src/connection-runtime/titlebar-effects.h"
#include "../sftp/sftp-fixture-client.h"

#include <algorithm>
#include <array>
#include <cstdlib>
#include <cstring>
#include <exception>
#include <filesystem>
#include <iostream>
#include <memory>
#include <stdexcept>
#include <utility>

namespace elder_terms_file_transfer_window_lifetime_test {

using namespace elder_terms;

static void expect(bool condition, const char *message) {
  if (!condition) throw std::runtime_error(message);
}

// Directory completion and cancellation are controlled here. Other operations
// retain the existing fixture's behavior rather than adding another filesystem mock.
class GatedClient final : public RemoteFileClient {
  std::shared_ptr<RemoteFileClient> delegate = create_sftp_fixture_client(false);
  cardio::primitives::manually_conditional pending{false};
public:
  bool complete_listing = false;
  std::optional<bool> operation_failure;
  cardio::primitives::manually_conditional listing_allowed{false};
  cardio::primitives::manually_conditional pane_enabled{false};
  cardio::primitives::manually_conditional started{false};
  cardio::primitives::manually_conditional cleanup_started{false};
  cardio::primitives::manually_conditional cleanup_allowed{false};
  bool cleanup_finished = false;
  bool allow_changes = true;

  RemoteFileCapabilities capabilities() const noexcept override {
    auto result = delegate->capabilities();
    result.write_operations = allow_changes;
    return result;
  }
  cardio::promise<RemoteDirectorySnapshot> load_directory_async(
      std::string path, cardio::cancellation cancellation) override {
    started.raise();
    if (operation_failure) throw RemoteFileError("Remote operation failed", *operation_failure);
    if (complete_listing) {
      co_await listing_allowed.wait(cancellation);
      co_return RemoteDirectorySnapshot{.canonical_path = "/remote/loaded", .entries = {}};
    }
    try {
      co_await pending.wait(cancellation);
      throw std::runtime_error("Directory request must be canceled during window close");
    } catch (const cardio::canceled_exception &) {
    }
    cleanup_started.raise();
    // Cleanup deliberately outlives the canceled operation's token, as GIO
    // close/delete cleanup can do after a file transfer has been interrupted.
    co_await cleanup_allowed.wait();
    cleanup_finished = true;
    co_return RemoteDirectorySnapshot{.canonical_path = std::move(path), .entries = {}};
  }
  cardio::promise<std::optional<RemoteFileAttributes>> lstat_async(
      std::string path, cardio::cancellation cancellation) override {
    return delegate->lstat_async(std::move(path), cancellation);
  }
  cardio::promise<std::string> read_link_async(
      std::string path, cardio::cancellation cancellation) override {
    return delegate->read_link_async(std::move(path), cancellation);
  }
  cardio::promise<void> make_directory_async(
      std::string path, std::optional<std::uint32_t> permissions,
      cardio::cancellation cancellation) override {
    return delegate->make_directory_async(std::move(path), permissions, cancellation);
  }
  cardio::promise<void> remove_file_async(std::string path, cardio::cancellation cancellation) override {
    return delegate->remove_file_async(std::move(path), cancellation);
  }
  cardio::promise<void> remove_directory_async(std::string path, cardio::cancellation cancellation) override {
    return delegate->remove_directory_async(std::move(path), cancellation);
  }
  cardio::promise<void> rename_async(std::string source, std::string destination,
                                    cardio::cancellation cancellation) override {
    return delegate->rename_async(std::move(source), std::move(destination), cancellation);
  }
  cardio::promise<void> make_symbolic_link_async(std::string target, std::string path,
                                                cardio::cancellation cancellation) override {
    return delegate->make_symbolic_link_async(std::move(target), std::move(path), cancellation);
  }
  cardio::promise<void> set_attributes_async(std::string path, RemoteFileAttributes attributes,
                                            cardio::cancellation cancellation) override {
    return delegate->set_attributes_async(std::move(path), std::move(attributes), cancellation);
  }
  cardio::promise<std::unique_ptr<RemoteFileReader>> open_read_async(
      std::string path, cardio::cancellation cancellation) override {
    return delegate->open_read_async(std::move(path), cancellation);
  }
  cardio::promise<std::unique_ptr<RemoteFileWriter>> open_write_async(
      std::string path, std::uint64_t expected_size, std::optional<std::uint32_t> permissions,
      cardio::cancellation cancellation) override {
    return delegate->open_write_async(std::move(path), expected_size, permissions, cancellation);
  }
  bool try_begin_transfer() override { return delegate->try_begin_transfer(); }
  void end_transfer() override { delegate->end_transfer(); }
};

static GtkWidget *find_widget(GtkWidget *widget, const char *name) {
  if (std::strcmp(gtk_widget_get_name(widget), name) == 0) return widget;
  if (!GTK_IS_CONTAINER(widget)) return nullptr;
  GList *children = gtk_container_get_children(GTK_CONTAINER(widget));
  GtkWidget *found = nullptr;
  for (GList *child = children; child != nullptr && found == nullptr; child = child->next) {
    found = find_widget(GTK_WIDGET(child->data), name);
  }
  g_list_free(children);
  return found;
}

static GdkRGBA foreground(GtkWidget *widget) {
  auto *context = gtk_widget_get_style_context(widget);
  GdkRGBA color{};
  gtk_style_context_get_color(context, gtk_style_context_get_state(context), &color);
  return color;
}

static void wait_for_draw(GtkWidget *widget) {
  bool drawn = false;
  const auto handler = g_signal_connect_after(widget, "draw",
      G_CALLBACK(+[](GtkWidget *, cairo_t *, gpointer data) {
        *static_cast<bool *>(data) = true;
        return FALSE;
      }), &drawn);
  gtk_widget_queue_draw(widget);
  while (!drawn) g_main_context_iteration(nullptr, TRUE);
  g_signal_handler_disconnect(widget, handler);
}

static bool has_red_connection_icon(GtkWidget *image) {
  if (gtk_image_get_storage_type(GTK_IMAGE(image)) != GTK_IMAGE_SURFACE) return false;
  cairo_surface_t *surface = nullptr;
  g_object_get(image, "surface", &surface, nullptr);
  if (!surface) return false;
  auto *pixel = gdk_pixbuf_get_from_surface(surface, 10, 10, 1, 1);
  cairo_surface_destroy(surface);
  if (!pixel) return false;
  const auto *data = gdk_pixbuf_read_pixels(pixel);
  const bool red = data[0] > 220 && data[1] < 35 && data[2] < 35;
  g_object_unref(pixel);
  return red;
}

static void check_exterior_colors(const std::shared_ptr<FileTransferWindow> &window) {
  auto *root = file_transfer_window_widget(window);
  auto *header = gtk_window_get_titlebar(GTK_WINDOW(root));
  auto *status = find_widget(root, "file_transfer_status_label");
  auto *indicator = find_widget(root, "conn_indicator_label");
  auto *theme = gtk_css_provider_new();
  gtk_css_provider_load_from_data(theme,
      "* { transition: none; } headerbar { color: #f0f0f0; }"
      "headerbar:backdrop { color: #c0c0c0; } label { color: inherit; }"
      "window { color: #000000; }", -1, nullptr);
  gtk_style_context_add_provider_for_screen(gdk_screen_get_default(), GTK_STYLE_PROVIDER(theme),
      GTK_STYLE_PROVIDER_PRIORITY_THEME + 1);
  wait_for_draw(root);
  const auto theme_status = foreground(status);
  GeneralColorSettings colors;
  colors.exterior_background = RgbColor{0x61, 0x35, 0x83};
  set_file_transfer_window_colors(window, colors);
  for (bool backdrop : {false, true, false}) {
    if (backdrop) gtk_widget_set_state_flags(header, GTK_STATE_FLAG_BACKDROP, FALSE);
    else gtk_widget_unset_state_flags(header, GTK_STATE_FLAG_BACKDROP);
    wait_for_draw(root);
    const auto expected = foreground(header);
    const auto actual = foreground(status);
    expect(expected.red > 0.95 && expected.green > 0.95 && expected.blue > 0.95,
        "Dark custom exterior surfaces must use a readable light foreground");
    expect(gdk_rgba_equal(&expected, &actual),
        "Custom exterior status text must share the header foreground in active and backdrop states");
    const auto indicator_color = foreground(indicator);
    expect(gdk_rgba_equal(&expected, &indicator_color),
        "Activity indicator captions must share the exterior foreground");
  }
  gtk_css_provider_load_from_data(theme,
      "* { transition: none; } headerbar { color: #204060; }"
      "label { color: inherit; } window { color: #000000; }", -1, nullptr);
  // Observe the painted frame after GTK has applied all theme invalidations.
  wait_for_draw(root);
  const auto changed_header = foreground(header);
  const auto changed_status = foreground(status);
  expect(gdk_rgba_equal(&changed_header, &changed_status),
      "Changing the GTK theme must preserve matching custom exterior text colors");
  set_file_transfer_window_colors(window, {});
  wait_for_draw(root);
  const auto default_status = foreground(status);
  expect(gdk_rgba_equal(&default_status, &theme_status),
      "Removing a custom background must restore the normal status theme color");
  gtk_style_context_remove_provider_for_screen(gdk_screen_get_default(), GTK_STYLE_PROVIDER(theme));
  g_object_unref(theme);
}

static cardio::promise<void> verify_async(
    std::shared_ptr<FileTransferWindow> window, std::shared_ptr<GatedClient> client,
    std::filesystem::path directory, cardio::dispatcher_group_glib &group,
    std::exception_ptr &failure) {
  std::optional<cardio::promise<void>> closing;
  try {
    show_file_transfer_window(window);
    GtkWidget *status = find_widget(file_transfer_window_widget(window), "file_transfer_status_bar");
    gint status_height = 0, image_height = 0, label_height = 0;
    gtk_widget_get_preferred_height(status, nullptr, &status_height);
    gtk_widget_get_preferred_height(find_widget(status, "conn_indicator_image"), nullptr, &image_height);
    gtk_widget_get_preferred_height(find_widget(status, "conn_indicator_label"), nullptr, &label_height);
    expect(status_height == image_height + label_height + 4,
           "File transfer status bar must use terminal height with two-pixel vertical margins");
    for (const bool auto_close : {false, true}) {
      for (const char *protocol : {"FTP", "FTPS", "SFTP", "WebDAV"}) {
        auto settings = create_default_settings({}, "Auto-close");
        set_setting_value(&settings, general_auto_close_setting_key(), SettingValue{auto_close});
        set_setting_value(&settings, make_setting_key("general", "show_indicators"), SettingValue{false});
        set_setting_value(&settings, general_compact_mode_setting_key(), SettingValue{auto_close});
        auto closing_window = create_file_transfer_window({
            .connection_name = "Auto-close", .protocol_name = protocol,
            .local_directory = "/tmp", .remote_directory = "/remote",
            .remote_file_hash = {}, .colors = {}, .closed = {},
            .settings = settings});
        show_file_transfer_window(closing_window);
        auto *root = file_transfer_window_widget(closing_window);
        auto *lamp = find_widget(auto_close ? gtk_window_get_titlebar(GTK_WINDOW(root)) : root, "conn_indicator_image");
        expect(lamp && !gtk_widget_is_visible(lamp), "Disabled lamps must stay hidden in normal and compact windows");
        set_file_transfer_window_connection_available(closing_window, true);
        set_file_transfer_window_connection_available(closing_window, false);
        const bool destroyed = file_transfer_window_widget(closing_window) == nullptr;
        if (!destroyed) {
          auto *notice = find_widget(file_transfer_window_widget(closing_window), "file_transfer_connection_notice_panel");
          expect(notice != nullptr && gtk_widget_get_visible(notice),
                 "Disconnected file browsers must display the reason and available actions");
          auto *background = find_widget(file_transfer_window_widget(closing_window), "file_transfer_jobs_paned");
          auto *dim = find_widget(file_transfer_window_widget(closing_window), "file_transfer_dim_overlay");
          expect(gtk_widget_get_visible(dim) && !gtk_widget_is_sensitive(background),
                 "Disconnected notices must dim and block the browsers and transfer jobs");
          set_file_transfer_window_connection_available(closing_window, false, "Connection reset by peer");
          set_file_transfer_window_connection_available(closing_window, false, "Connection is closed");
          auto *reason = find_widget(notice, "file_transfer_connection_notice_message_label");
          expect(std::strcmp(gtk_label_get_text(GTK_LABEL(reason)), "Connection reset by peer") == 0,
                 "The first detailed disconnection reason must survive later cleanup errors");
          expect(!gtk_widget_get_visible(find_widget(notice, "file_transfer_reconnect_button")),
                 "A window without a reconnect callback must offer only Close");
          show_file_transfer_window_connection_error(closing_window, "Connection failed", "Authentication rejected", {});
          expect(gtk_widget_get_visible(dim) && !gtk_widget_is_sensitive(background),
                 "Connection failures must keep the same modal background as disconnections");
          gtk_button_clicked(GTK_BUTTON(find_widget(notice, "file_transfer_connection_notice_cancel_button")));
          expect(file_transfer_window_widget(closing_window) == nullptr,
                 "Close on the notice must close a window without reconnection support");
        }
        co_await close_file_transfer_window_async(closing_window);
        expect(!destroyed, "Unexpected file transfer disconnection must retain the reason even with auto-close");
      }
    }
    for (const bool close_during_reconnect : {false, true}) {
      auto settings = create_default_settings({}, "Reconnect");
      set_setting_value(&settings, general_auto_close_setting_key(), SettingValue{false});
      auto old_client = std::make_shared<GatedClient>();
      unsigned reconnects = 0;
      cardio::primitives::manually_conditional reconnected{false};
      std::shared_ptr<FileTransferWindow> reconnect_window;
      reconnect_window = create_file_transfer_window({
          .connection_name = "Reconnect", .protocol_name = "FTP",
          .local_directory = "/tmp", .remote_directory = "/remote",
          .remote_file_hash = {}, .colors = {}, .closed = {}, .settings = settings,
          .reconnect = [&](SettingsStore current) -> cardio::promise<void> {
            expect(!general_auto_close(current), "Reconnect must receive the current settings");
            ++reconnects;
            attach_file_transfer_window_client(reconnect_window, create_sftp_fixture_client(false));
            reconnected.raise();
            co_return;
          }});
      show_file_transfer_window(reconnect_window);
      attach_file_transfer_window_client(reconnect_window, old_client);
      co_await old_client->started.wait();
      set_file_transfer_window_connection_available(reconnect_window, false);
      auto *root = file_transfer_window_widget(reconnect_window);
      auto *button = find_widget(root, "file_transfer_reconnect_button");
      auto *dim = find_widget(root, "file_transfer_dim_overlay");
      expect(button && gtk_widget_get_visible(button), "Disconnected FTP must offer reconnect");
      gtk_button_clicked(GTK_BUTTON(button));
      expect(!gtk_widget_get_visible(button), "Reconnect must prevent duplicate attempts");
      gtk_button_clicked(GTK_BUTTON(button));
      co_await old_client->cleanup_started.wait();
      expect(reconnects == 0, "Reconnect must wait for old operation cleanup");
      std::optional<cardio::promise<void>> reconnect_closing;
      if (close_during_reconnect) reconnect_closing.emplace(close_file_transfer_window_async(reconnect_window));
      old_client->cleanup_allowed.raise();
      if (close_during_reconnect) {
        co_await *reconnect_closing;
        expect(reconnects == 0, "Closing during cleanup must not reopen the connection");
      } else {
        co_await reconnected.wait();
        expect(reconnects == 1 && !gtk_widget_get_visible(dim) && !gtk_widget_get_visible(button),
               "Successful reconnect must restore the browser and hide the overlay");
        co_await close_file_transfer_window_async(reconnect_window);
      }
    }
    for (const bool connection_lost : {false, true}) {
      auto failing = std::make_shared<GatedClient>();
      failing->operation_failure = connection_lost;
      unsigned disconnections = 0;
      std::string reason;
      auto observed = create_activity_file_client(failing, [](ActivityIndicatorId) {},
          [&disconnections, &reason](std::string message) { ++disconnections; reason = std::move(message); });
      bool rejected = false;
      try { (void)co_await observed->load_directory_async("/remote", {}); }
      catch (const RemoteFileError &) { rejected = true; }
      expect(rejected && disconnections == (connection_lost ? 1U : 0U),
             "Only transport failures must notify a file browser disconnection");
      expect(reason == (connection_lost ? "Remote operation failed" : ""),
             "Disconnection callbacks must preserve the transport failure reason");
    }
    std::vector<ActivityIndicatorId> activity;
    auto observed = create_activity_file_client(create_sftp_fixture_client(false),
        [&activity](ActivityIndicatorId id) { activity.push_back(id); }, {});
    const auto listing = co_await observed->load_directory_async("/remote", {});
    expect(!listing.entries.empty() && activity == std::vector{ActivityIndicatorId::sd, ActivityIndicatorId::rd},
           "Directory requests and replies must report SD and RD");
    auto opening = observed->open_read_async("/remote/readme.txt", {});
    auto reader = std::move(co_await opening);
    activity.clear();
    std::array<std::byte, 128> bytes{};
    const auto size = co_await reader->read_async(bytes, {});
    expect(size > 0 && activity == std::vector{ActivityIndicatorId::rd},
           "Downloaded chunks must report RD");
    activity.clear();
    expect(co_await reader->read_async(bytes, {}) == 0 && activity.empty(),
           "EOF must not report received data");
    co_await reader->close_async({});
    auto creating = observed->open_write_async("/remote/upload.txt", size, std::nullopt, {});
    auto writer = std::move(co_await creating);
    activity.clear();
    co_await writer->write_all_async(std::span<const std::byte>(bytes.data(), size), {});
    expect(activity == std::vector{ActivityIndicatorId::sd}, "Uploaded chunks must report SD");
    co_await writer->close_async({});
    expect((co_await observed->lstat_async("/remote/upload.txt", {}))->size == size,
           "Activity observation must preserve the remote upload");

    GtkWidget *connection_image = find_widget(file_transfer_window_widget(window), "conn_indicator_image");
    expect(GTK_IS_IMAGE(connection_image), "File browser must expose CONN");
    auto *off_icon = gtk_image_get_pixbuf(GTK_IMAGE(connection_image));
    show_file_transfer_window(window);
    attach_file_transfer_window_client(window, client);
    co_await client->started.wait();
    expect(gtk_image_get_pixbuf(GTK_IMAGE(connection_image)) != off_icon,
           "Attaching an authenticated service must activate CONN");
    check_exterior_colors(window);
    GtkWidget *root = file_transfer_window_widget(window);
    for (const char *id : {"conn_indicator_image", "sd_indicator_image", "rd_indicator_image"}) {
      expect(GTK_IS_IMAGE(find_widget(root, id)), "File browser must expose CONN, SD and RD indicators");
    }
    GtkWidget *menu_button = find_widget(gtk_window_get_titlebar(GTK_WINDOW(root)), "application_menu_button");
    expect(GTK_IS_MENU_BUTTON(menu_button), "File browser must expose a settings menu button");
    GtkWidget *menu = GTK_WIDGET(gtk_menu_button_get_popup(GTK_MENU_BUTTON(menu_button)));
    expect(find_widget(menu, "settings_menu_item") != nullptr &&
           find_widget(menu, "about_menu_item") != nullptr,
           "File browser menu must offer Settings and About");
    const auto icon_path = directory / "red-icon.png";
    auto *red_image = gdk_pixbuf_new(GDK_COLORSPACE_RGB, TRUE, 8, 2, 2);
    expect(red_image != nullptr, "Test icon must allocate");
    gdk_pixbuf_fill(red_image, 0xff0000ffU);
    GError *icon_error = nullptr;
    const bool icon_saved = gdk_pixbuf_save(red_image, icon_path.c_str(), "png",
                                             &icon_error, nullptr);
    g_object_unref(red_image);
    if (icon_error != nullptr) g_error_free(icon_error);
    expect(icon_saved, "Test icon must save");
    auto *title_icon = find_widget(gtk_window_get_titlebar(GTK_WINDOW(root)),
                                   "file_transfer_connection_icon");
    expect(GTK_IS_IMAGE(title_icon), "File browser must expose its title icon");
    cardio::primitives::manually_conditional red_loaded{false};
    const auto icon_handler = g_signal_connect(title_icon, "notify::surface",
        G_CALLBACK(+[](GObject *image, GParamSpec *, gpointer data) {
          if (has_red_connection_icon(GTK_WIDGET(image)))
            static_cast<cardio::primitives::manually_conditional *>(data)->raise();
        }), &red_loaded);
    set_file_transfer_window_connection_icon(window, "file:" + icon_path.string());
    co_await red_loaded.wait();
    g_signal_handler_disconnect(title_icon, icon_handler);
    expect(has_red_connection_icon(title_icon),
           "File browser title must show the selected red image");
    GtkWidget *frame = find_widget(root, "file_transfer_remote_group");
    GtkWidget *tree = find_widget(root, "file_transfer_remote_tree");
    GtkWidget *path = find_widget(root, "file_transfer_remote_path_entry");
    expect(frame != nullptr && tree != nullptr && path != nullptr,
           "The remote browser must expose its controls");
    for (const char *id : {"file_transfer_local_tree", "file_transfer_remote_tree"}) {
      auto *browser = GTK_TREE_VIEW(find_widget(root, id));
      auto *column = gtk_tree_view_get_column(browser, 0);
      GList *cells = gtk_cell_layout_get_cells(GTK_CELL_LAYOUT(column));
      GtkTreeIter entry;
      auto *model = gtk_tree_view_get_model(browser);
      gtk_tree_store_append(GTK_TREE_STORE(model), &entry, nullptr);
      gtk_tree_store_set(GTK_TREE_STORE(model), &entry, 0, "Icon test.PDF", 7, "image/picture_as_pdf", -1);
      gtk_tree_view_column_cell_set_cell_data(column, model, &entry, FALSE, FALSE);
      auto *surface = static_cast<cairo_surface_t *>(g_object_get_data(G_OBJECT(cells->data), "node-icon"));
      expect(surface != nullptr && cairo_surface_status(surface) == CAIRO_STATUS_SUCCESS,
          "File rows must provide a decoded drawable icon");
      // Check the actual cell rendering, including the visible glyph size and
      // colors on light/dark backgrounds and selected rows, not the source PNG.
      auto *renderer = GTK_CELL_RENDERER(cells->data);
      const int scale = gtk_widget_get_scale_factor(GTK_WIDGET(browser));
      const GdkRectangle area{0, 0, 120, 24};
      for (const char *icon : {"file/folder", "editor/insert_drive_file"}) {
        gtk_tree_store_set(GTK_TREE_STORE(model), &entry, 7, icon, -1);
        gtk_tree_view_column_cell_set_cell_data(column, model, &entry, FALSE, FALSE);
        for (const auto background : {RgbColor{24, 60, 88}, RgbColor{224, 232, 240}}) {
          for (const auto flags : {GtkCellRendererState(0), GTK_CELL_RENDERER_SELECTED}) {
            auto *canvas = cairo_image_surface_create(CAIRO_FORMAT_ARGB32, area.width * scale, area.height * scale);
            cairo_surface_set_device_scale(canvas, scale, scale);
            auto *cr = cairo_create(canvas);
            cairo_set_source_rgb(cr, background.red / 255.0, background.green / 255.0, background.blue / 255.0);
            cairo_paint(cr);
            gtk_cell_renderer_render(renderer, cr, GTK_WIDGET(browser), &area, &area, flags);
            cairo_destroy(cr);
            auto *rendered = gdk_pixbuf_get_from_surface(canvas, 0, 0, area.width * scale, area.height * scale);
            cairo_surface_destroy(canvas);
            expect(rendered != nullptr, "Rendered tree rows must be readable");
            const auto *pixels = gdk_pixbuf_read_pixels(rendered);
            const int stride = gdk_pixbuf_get_rowstride(rendered);
            const int channels = gdk_pixbuf_get_n_channels(rendered);
            int left = 20 * scale, top = area.height * scale, right = -1, bottom = -1;
            int white = 0, dark_outline = 0;
            for (int y = 0; y < area.height * scale; ++y) {
              for (int x = 0; x < 20 * scale; ++x) {
                const auto *pixel = pixels + y * stride + x * channels;
                if (std::abs(int(pixel[0]) - background.red) < 24 &&
                    std::abs(int(pixel[1]) - background.green) < 24 &&
                    std::abs(int(pixel[2]) - background.blue) < 24) continue;
                left = std::min(left, x); right = std::max(right, x);
                top = std::min(top, y); bottom = std::max(bottom, y);
                white += pixel[0] > 220 && pixel[1] > 220 && pixel[2] > 220;
                // Antialiasing blends the thin black outline with the background.
                dark_outline += pixel[0] < 80 && pixel[1] < 80 && pixel[2] < 80;
              }
            }
            g_object_unref(rendered);
            expect(std::max(right - left + 1, bottom - top + 1) >= 15 * scale &&
                std::max(right - left + 1, bottom - top + 1) <= 16 * scale,
                "Visible tree glyphs must fill approximately 16 logical pixels without increasing the row height");
            expect(white > dark_outline && dark_outline > 0,
                "Tree glyphs must have a white body and a black outline in both selection states");
            expect(top >= 3 * scale && bottom < 21 * scale && right < 20 * scale,
                "Tree glyphs must stay centered and clear of the filename");
          }
        }
      }
      auto *entry_path = gtk_tree_model_get_path(model, &entry);
      const int row = gtk_tree_path_get_indices(entry_path)[0];
      auto *size_column = gtk_tree_view_get_column(browser, 1);
      GdkRectangle size_area{};
      gtk_tree_view_get_cell_area(browser, entry_path, size_column, &size_area);
      auto *size_cells = gtk_cell_layout_get_cells(GTK_CELL_LAYOUT(size_column));
      for (const auto bytes : {260, 999'999'999}) {
        auto *label = g_format_size(bytes);
        gtk_tree_store_set(GTK_TREE_STORE(model), &entry, 1, label, -1);
        g_free(label);
        gtk_tree_view_column_cell_set_cell_data(size_column, model, &entry, FALSE, FALSE);
        int width = 0;
        gtk_cell_renderer_get_preferred_width(
            GTK_CELL_RENDERER(size_cells->data), GTK_WIDGET(browser), nullptr, &width);
        expect(size_area.width >= width, "The size column must fit the complete value and unit");
      }
      g_list_free(size_cells);
      gtk_tree_path_free(entry_path);
      auto *accessible = atk_table_ref_at(ATK_TABLE(gtk_widget_get_accessible(GTK_WIDGET(browser))), row, 0);
      expect(accessible && g_strcmp0(atk_object_get_name(accessible), "Icon test.PDF") == 0,
          "Icons must preserve the accessible file name");
      g_object_unref(accessible);
      gtk_tree_store_remove(GTK_TREE_STORE(model), &entry);
      g_list_free(cells);
      expect(gtk_tree_selection_get_mode(gtk_tree_view_get_selection(browser)) == GTK_SELECTION_MULTIPLE,
          "Tree icons must preserve multiple selection");
    }
    expect(!gtk_widget_is_sensitive(tree) && !gtk_widget_is_sensitive(path),
           "Directory loading must prevent selecting stale rows or editing an overwritten path");
    GList *menus = gtk_menu_get_for_attach_widget(tree);
    expect(menus != nullptr, "The remote browser must expose its context menu");
    GtkWidget *rename = find_widget(GTK_WIDGET(menus->data), "file_transfer_remote_rename_item");
    GtkWidget *remove = find_widget(GTK_WIDGET(menus->data), "file_transfer_remote_delete_item");
    expect(rename != nullptr && remove != nullptr,
           "The browser context menu must expose rename and delete");
    expect(!gtk_widget_is_sensitive(rename) && !gtk_widget_is_sensitive(remove),
           "Directory loading must disable actions in the separately attached menu");
    if (client->complete_listing) {
      g_signal_connect(frame, "notify::sensitive",
          G_CALLBACK(+[](GtkWidget *widget, GParamSpec *, gpointer data) {
            if (gtk_widget_is_sensitive(widget)) {
              static_cast<GatedClient *>(data)->pane_enabled.raise();
            }
          }), client.get());
      auto *header = gtk_window_get_titlebar(GTK_WINDOW(root));
      expect(!titlebar_effects_running(header), "An unanswered request must not animate the receive effect");
      client->listing_allowed.raise();
      co_await client->pane_enabled.wait();
      expect(titlebar_effects_running(header), "A remote directory reply must animate the file browser titlebar");
      expect(gtk_widget_is_sensitive(tree) && gtk_widget_is_sensitive(path),
             "The browser must accept input after directory loading completes");
      expect(!gtk_widget_is_sensitive(rename) && !gtk_widget_is_sensitive(remove),
             "Rename and delete must stay disabled until an item is selected");
      auto *create = find_widget(GTK_WIDGET(menus->data), "file_transfer_remote_new_directory_item");
      expect(create && gtk_widget_is_sensitive(create) == client->allow_changes,
             "Remote folder creation must respect the client's write capability");
      expect(std::strcmp(gtk_entry_get_text(GTK_ENTRY(path)), "/remote/loaded") == 0,
             "The canonical path must be applied before input is enabled");
      cardio::primitives::manually_conditional local_idle{false};
      GtkWidget *local_frame = find_widget(root, "file_transfer_local_group");
      const auto idle_handler = g_signal_connect(local_frame, "notify::sensitive",
          G_CALLBACK(+[](GtkWidget *widget, GParamSpec *, gpointer data) {
            if (gtk_widget_get_sensitive(widget)) {
              static_cast<cardio::primitives::manually_conditional *>(data)->raise();
            }
          }), &local_idle);
      if (!gtk_widget_get_sensitive(local_frame)) co_await local_idle.wait();
      local_idle.drop();
      GtkWidget *local_path = find_widget(root, "file_transfer_local_path_entry");
      gtk_entry_set_text(GTK_ENTRY(local_path), "/elder-terms-test-missing-local-directory");
      g_signal_emit_by_name(local_path, "activate");
      co_await local_idle.wait();
      g_signal_handler_disconnect(local_frame, idle_handler);
      GtkWidget *local_error = nullptr;
      GList *error_windows = gtk_window_list_toplevels();
      for (auto *item = error_windows; item != nullptr; item = item->next) {
        auto *candidate = GTK_WIDGET(item->data);
        if (std::strcmp(gtk_widget_get_name(candidate), "file_transfer_operation_error_dialog") == 0) local_error = candidate;
      }
      g_list_free(error_windows);
      expect(local_error != nullptr, "Local browser errors must be reported in a modal dialog");
      gtk_widget_destroy(local_error);
      g_signal_emit_by_name(find_widget(menu, "settings_menu_item"), "activate");
      GList *toplevels = gtk_window_list_toplevels();
      GtkWidget *settings_dialog = nullptr;
      for (auto *item = toplevels; item != nullptr; item = item->next) {
        auto *candidate = GTK_WIDGET(item->data);
        if (std::strcmp(gtk_widget_get_name(candidate), "settings_dialog") == 0) settings_dialog = candidate;
      }
      g_list_free(toplevels);
      expect(settings_dialog != nullptr &&
             find_widget(settings_dialog, "settings_widget_root") != nullptr,
             "Settings menu must open the shared runtime settings editor");
      expect(gtk_window_get_transient_for(GTK_WINDOW(settings_dialog)) == GTK_WINDOW(root),
             "Settings must belong to the file browser");
      auto *icon_selection = find_widget(settings_dialog,
                                         "settings_general_icon_selection");
      expect(GTK_IS_LABEL(icon_selection) &&
             std::strcmp(gtk_label_get_text(GTK_LABEL(icon_selection)), "red-icon.png") == 0,
             "File browser Settings must retain the runtime icon selection");
      set_file_transfer_window_connection_available(window, false);
      expect(gtk_image_get_pixbuf(GTK_IMAGE(connection_image)) == off_icon,
             "Disconnected service must deactivate CONN");
      set_file_transfer_window_connection_available(window, true);
      GtkWidget *auto_close = find_widget(settings_dialog, "settings_general_auto_close_combo");
      expect(auto_close != nullptr &&
             find_widget(find_widget(settings_dialog, "settings_general_page"), "settings_general_auto_close_combo") == auto_close,
             "File browser auto-close must be editable on General");
      auto *receive = find_widget(settings_dialog, "settings_general_receive_effect_combo");
      expect(GTK_IS_COMBO_BOX(receive), "File browser receive intensity must be editable on General");
      gtk_combo_box_set_active_id(GTK_COMBO_BOX(receive), "disabled");
      gtk_button_clicked(GTK_BUTTON(find_widget(settings_dialog, "settings_apply_button")));
      notify_titlebar_receive(header);
      expect(!titlebar_effects_running(header), "Applying Disabled must suppress file browser receive effects");
      gtk_combo_box_set_active_id(GTK_COMBO_BOX(receive), "strong");
      gtk_button_clicked(GTK_BUTTON(find_widget(settings_dialog, "settings_apply_button")));
      notify_titlebar_receive(header);
      expect(titlebar_effects_running(header), "Applying Strong must restore file browser receive effects");
      gtk_combo_box_set_active(GTK_COMBO_BOX(auto_close), 1);
      gtk_button_clicked(GTK_BUTTON(find_widget(settings_dialog, "settings_apply_button")));
      set_file_transfer_window_connection_available(window, false);
      expect(file_transfer_window_widget(window) != nullptr,
             "Applying auto-close must not discard an unexpected file transfer disconnection");
      closing.emplace(close_file_transfer_window_async(window));
      co_await *closing;
    } else {
      closing.emplace(close_file_transfer_window_async(window));
      co_await client->cleanup_started.wait();
      expect(file_transfer_window_widget(window) == nullptr,
             "Window close must destroy the GTK window before waiting for cleanup");
      expect(!closing->is_ready(),
             "Window close must wait for canceled operations to finish cleanup");
      client->cleanup_allowed.raise();
      co_await *closing;
      expect(client->cleanup_finished,
             "Window close returned before canceled directory cleanup finished");
      co_await close_file_transfer_window_async(window);
    }
  } catch (...) {
    failure = std::current_exception();
    client->cleanup_allowed.raise();
    if (!closing) closing.emplace(close_file_transfer_window_async(window));
  }
  if (closing) {
    try { co_await *closing; } catch (...) {
      if (!failure) failure = std::current_exception();
    }
  }
  group.shutdown();
}

} // namespace elder_terms_file_transfer_window_lifetime_test

int main(int argc, char **argv) {
  using namespace elder_terms_file_transfer_window_lifetime_test;
  gtk_init(&argc, &argv);
  std::array<char, 64> path{};
  const std::string pattern = "/tmp/elder-terms-window-lifetime-XXXXXX";
  std::copy(pattern.begin(), pattern.end(), path.begin());
  if (::mkdtemp(path.data()) == nullptr) return 1;
  std::exception_ptr failure;
  for (const auto &[complete_listing, allow_changes] :
       {std::pair{false, true}, std::pair{true, true}, std::pair{true, false}}) {
    cardio::dispatcher_group_glib group;
    cardio::dispatcher_host_glib dispatcher(group);
    auto client = std::make_shared<GatedClient>();
    client->complete_listing = complete_listing;
    client->allow_changes = allow_changes;
    auto settings = create_default_settings({}, "Window lifetime");
    set_setting_value(&settings, general_auto_close_setting_key(), SettingValue{false});
    auto window = create_file_transfer_window({
        .connection_name = "Window lifetime", .protocol_name = "FTP",
        .local_directory = path.data(), .remote_directory = "/remote",
        .remote_file_hash = {}, .colors = {}, .closed = {},
        .settings = settings});
    auto task = verify_async(window, client, path.data(), group, failure);
    dispatcher.park();
    if (failure) break;
  }
  std::filesystem::remove_all(path.data());
  try {
    if (failure) std::rethrow_exception(failure);
    std::cout << "file-transfer-window-lifetime-test: PASS\n";
    return 0;
  } catch (const std::exception &error) {
    std::cerr << "file-transfer-window-lifetime-test: FAIL: " << error.what() << '\n';
    return 1;
  }
}
