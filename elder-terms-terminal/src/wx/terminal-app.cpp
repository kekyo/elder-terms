// elder-terms: A terminal application, inspired by personal computing in the 1990s.
// Copyright (c) Kouji Matsui. (@kekyo@mi.kekyo.net)
// Under MIT.
// https://github.com/kekyo/elder-terms/

#include "terminal-host.h"
#include "terminal-caption.h"
#include "../../../elder-terms/src/wx-local-launcher.h"
#include "../../../shared/src/wx-menu-label.h"
#include "../../../elder-terms/src/connection-catalog.h"
#include "../../../elder-terms-file-transfer/src/file-transfer/wx-file-profile.h"
#include "terminal-shortcut.h"
#include "wx-terminal-transfer-dialog.h"
#include "../../../shared/src/connection-runtime/indicator-tint.h"

#include <elder-terms/settings/local-session-settings.h>
#ifdef __WXGTK__
#include <elder-terms/localization.h>
#include "application-version-config.h"
#include "../../../elder-terms/src/wx-connection-icon.h"
#include "../../../elder-terms/src/wx-launcher-control.h"
#include "../../../elder-terms/src/wx-launcher-desktop.h"
#include "../terminal-session-detail.h"
#include "../terminal-new-window.h"
#include "wx-terminal-dock.h"
#include "../titlebar-dock.h"
#include <elder-terms/connection-identity.h>
#include "../../../shared/src/connection-runtime/widget-background.h"
#include "../../../shared/src/connection-runtime/launch-options.h"
#include <elder-terms/settings.h>
#include <elder-terms/settings/log-settings.h>
#include <gtk/gtk.h>
#include <libintl.h>
#include <wx/translation.h>
#endif
#include <algorithm>
#include <vector>
#include <wx/tglbtn.h>
#include <cstdio>
#include <filesystem>
#include <optional>
#include <wx/app.h>
#include <wx/accel.h>
#include <wx/msgdlg.h>
#include <wx/button.h>
#include <wx/choice.h>
#include <wx/choicdlg.h>
#include <wx/dialog.h>
#include <wx/textctrl.h>
#include <wx/filename.h>
#include <wx/frame.h>
#include <wx/imagpng.h>
#include <wx/statbmp.h>
#include <wx/stdpaths.h>
#include <wx/menu.h>
#include <wx/panel.h>
#include <wx/sizer.h>
#include <wx/settings.h>
#include <wx/stattext.h>
#include <wx/timer.h>
#include <wx/utils.h>
#include <wx/weakref.h>
#ifdef __WXGTK__
#include <elder-terms/settings/settings-store-io.h>
#endif

namespace elder_terms {

static constexpr int move_terminal = wxID_HIGHEST + 1;
static constexpr int open_modem = wxID_HIGHEST + 3;
static constexpr int new_tab = wxID_HIGHEST + 4;
static constexpr int next_tab = wxID_HIGHEST + 5;
static constexpr int compact_mode = wxID_HIGHEST + 6;
static constexpr int open_files = wxID_HIGHEST + 2;

static constexpr int application_menu = wxID_HIGHEST + 7;
static constexpr int transfer_menu = wxID_HIGHEST + 8;
static constexpr int context_menu = wxID_HIGHEST + 9;
static constexpr int copy_link = wxID_HIGHEST + 10;
static constexpr int send_break = wxID_HIGHEST + 11;
static constexpr int toggle_logging = wxID_HIGHEST + 12;
static constexpr int send_text_file = wxID_HIGHEST + 13;

static constexpr int join_window = wxID_HIGHEST + 14;
static constexpr int modem_mode_base = wxID_HIGHEST + 40;
static constexpr int tab_key_base = wxID_HIGHEST + 15;

void request_tab_command(wxWindow &parent, TerminalTabCommand command) {
  wxQueueEvent(wxGetTopLevelParent(&parent),
               new wxCommandEvent(wxEVT_MENU, tab_key_base + static_cast<int>(command)));
}

void request_terminal_menu(wxFrame &frame, TerminalMenu menu) {
  wxQueueEvent(&frame, new wxCommandEvent(wxEVT_MENU,
      menu == TerminalMenu::application ? application_menu : transfer_menu));
}

bool route_terminal_pointer(wxWindow &parent, const boxrig_mouse_event &event) {
  if (event.button == BOXRIG_MOUSE_BUTTON_RIGHT &&
      (event.action == BOXRIG_MOUSE_PRESS || event.action == BOXRIG_MOUSE_RELEASE)) {
    // Wait until the matching release can no longer dismiss the menu.
    if (event.action == BOXRIG_MOUSE_RELEASE)
      wxQueueEvent(wxGetTopLevelParent(&parent), new wxCommandEvent(wxEVT_MENU, context_menu));
    return true;
  }
  if (event.modifiers != BOXRIG_MODIFIER_CONTROL ||
      (event.button != BOXRIG_MOUSE_BUTTON_WHEEL_UP && event.button != BOXRIG_MOUSE_BUTTON_WHEEL_DOWN))
    return false;
  // A visual zoom can change metrics only after boxrig finishes the frame.
  if (event.action == BOXRIG_MOUSE_PRESS) {
    const int id = event.button == BOXRIG_MOUSE_BUTTON_WHEEL_UP ? wxID_ZOOM_IN : wxID_ZOOM_OUT;
    wxQueueEvent(wxGetTopLevelParent(&parent), new wxCommandEvent(wxEVT_MENU, id));
  }
  return true;
}

bool route_terminal_shortcut(wxWindow &parent, const boxrig_key_event &event,
                             int &command_on_release) {
  int id = wxID_NONE;
  const auto key = event.base_layout_codepoint ? event.base_layout_codepoint : event.codepoint;
  // The native router captures an application key until its release. If a
  // separate tab or window takes focus first, the next ordinary key can be lost.
  const auto command = key == 'f' ? open_files : key == 'm' ? open_modem :
                       key == 't' ? new_tab : event.key == BOXRIG_KEY_TAB ? next_tab : 0;
  if (command && command_on_release == command) {
    if (event.action == BOXRIG_KEY_RELEASE) {
      command_on_release = 0;
      wxQueueEvent(wxGetTopLevelParent(&parent), new wxCommandEvent(wxEVT_MENU, command));
    }
    return true;
  }
  if (command && event.action == BOXRIG_KEY_PRESS &&
      event.modifiers == (command == next_tab ? BOXRIG_MODIFIER_CONTROL :
                          (BOXRIG_MODIFIER_CONTROL | BOXRIG_MODIFIER_SHIFT))) {
    command_on_release = command;
    return true;
  }
  if (event.modifiers == BOXRIG_MODIFIER_CONTROL) {
    if (key == ',') id = wxID_PREFERENCES;
    if (key == '=' || key == '+' || event.key == BOXRIG_KEY_KP_ADD) id = wxID_ZOOM_IN;
    if (key == '-' || event.key == BOXRIG_KEY_KP_SUBTRACT) id = wxID_ZOOM_OUT;
  }
  if (event.modifiers == (BOXRIG_MODIFIER_CONTROL | BOXRIG_MODIFIER_SHIFT)) {
    if (key == 'c') id = wxID_COPY;
    if (key == 'v') id = wxID_PASTE;
    if (key == 'w') id = wxID_CLOSE;
    if (key == 'r') id = wxID_REFRESH;
  }
  if (id == wxID_NONE) return false;
  // The current key callback borrows the widget. Complete it before moving
  // the native surface, changing focus or closing the connection.
  if (event.action == BOXRIG_KEY_PRESS)
    wxQueueEvent(wxGetTopLevelParent(&parent), new wxCommandEvent(wxEVT_MENU, id));
  return true;
}

class TerminalApp final : public wxApp {
  wxFrame *launcher = nullptr;
#ifdef __WXGTK__
  std::unique_ptr<WxLauncherControl> launcher_control;
#endif
  struct Group;
  struct Tab {
    std::weak_ptr<Group> group;
    TerminalSource source;
    std::filesystem::path profile_path;
    wxWeakRef<wxFrame> editor;
    TerminalFrameSettings appearance;
    std::unique_ptr<TerminalHost> terminal;
    wxPanel *panel = nullptr;
    wxPanel *row = nullptr;
    wxToggleButton *button = nullptr;
#ifdef __WXGTK__
    cardio::cancellation_source icon_load;
    ~Tab() { (void)icon_load.cancel(); }
#endif
    wxButton *retry = nullptr;
    wxString title = "elder-terms";
    wxString identity;
#ifdef __WXGTK__
    std::string id = generate_connection_id();
#endif
    bool stopping = false;
    bool sent = false;
    bool received = false;
    bool bell = false;
    wxBitmapBundle custom_on, custom_off;
    wxEvtHandler notifications;
    wxTimer pulse{&notifications};
  };
  using TabPtr = std::shared_ptr<Tab>;
  struct Group {
    wxFrame *frame = nullptr;
    TerminalCaption caption;
    wxBoxSizer *panes = nullptr;
    wxPanel *strip = nullptr;
    wxPanel *status = nullptr;
    wxStaticText *message = nullptr;
    wxButton *reconnect = nullptr;
    wxButton *cancel_text = nullptr;
    struct Lamp {
      wxStaticBitmap *icon = nullptr;
      wxBoxSizer *column = nullptr;
      bool active = false;
    };
    wxBitmapBundle off, on;
    std::array<Lamp, activity_indicator_count()> lamps;
    std::vector<TabPtr> tabs;
    TabPtr selected;
    std::weak_ptr<Group> origin;
    std::size_t original_index = 0;
    bool busy = false;
    bool closing = false;
    bool retired = false;
    bool compact = false;
  };
  using GroupPtr = std::shared_ptr<Group>;
  std::vector<GroupPtr> groups;

  void modem_transfer(const TabPtr &tab) {
    if (tab->terminal) show_wx_modem_transfer_dialog(*tab->terminal);
  }

  static bool is_remote(const Tab &tab) {
    return std::holds_alternative<RemoteConnectionProfile>(tab.source);
  }

  static void show_activity(const TabPtr &tab) {
    const auto group = tab->group.lock();
    if (!group || group->retired) return;
    const auto &host = tab->terminal;
    const bool paused = host && host->reconnect && !host->disconnect_reason.empty();
    const auto title = paused ? _("Disconnected") + " - " + tab->title :
        tab->bell ? "[BEL] " + tab->title : tab->title;
    if (tab->button) {
      if (tab->button->GetLabelText() != title.Left(24))
        tab->button->SetLabelText(title.Left(24));
    }
    if (group->selected != tab) return;
    if (group->frame->GetTitle() != title) {
      group->frame->SetTitle(title);
#ifdef __WXGTK__
      refresh_wx_launcher_desktop_windows();
#endif
    }
    const bool sending = host && host->sending_text;
    const auto message = paused ? wxString::FromUTF8(host->disconnect_reason) :
        host && !host->send_status.empty() ? wxString::FromUTF8(host->send_status) : tab->identity;
    if (group->message->GetLabel() != message || group->reconnect->IsShown() != paused ||
        group->cancel_text->IsShown() != sending) {
      group->message->SetLabelText(message);
      group->message->SetToolTip(message);
      group->reconnect->Show(paused);
      group->cancel_text->Show(sending);
      group->status->Show(paused || sending || !group->compact);
      group->frame->Layout();
      group->status->Layout();
    }
    for (const auto id : activity_indicator_ids) {
      const auto index = activity_indicator_index(id);
      auto &lamp = group->lamps[index];
      const bool active = id == ActivityIndicatorId::conn ? host && host->connected :
          id == ActivityIndicatorId::sd ? tab->sent :
          id == ActivityIndicatorId::rd ? tab->received : host && host->indicators[index];
      if (lamp.active != active) {
        lamp.active = active;
        const auto &custom = active ? tab->custom_on : tab->custom_off;
        lamp.icon->SetBitmap(custom.IsOk() ? custom : active ? group->on : group->off);
      }
    }
  }

  static void update_title(const TabPtr &tab, wxString title) {
    tab->title = std::move(title);
    if (tab->button) tab->button->SetToolTip(tab->title);
    show_activity(tab);
  }

  static void notify(const TabPtr &tab, TerminalSignal signal) {
    if (tab->stopping) return;
    if (signal == TerminalSignal::bell) {
      if (tab->bell) return;
      tab->bell = true;
#ifndef __WXGTK__
      wxBell();
#endif
      tab->pulse.StartOnce(450);
    } else if (signal != TerminalSignal::connection) {
      auto &led = signal == TerminalSignal::sent ? tab->sent : tab->received;
      if (led) return;
      led = true;
      if (!tab->pulse.IsRunning()) tab->pulse.StartOnce(160);
    }
    if (auto group = tab->group.lock(); group && !group->retired && group->selected == tab) {
      if (signal == TerminalSignal::received && group->caption.receive) group->caption.receive();
      if (signal == TerminalSignal::bell && group->caption.bell) group->caption.bell();
    }
    show_activity(tab);
  }

  static void update_border(const GroupPtr &group, const TabPtr &tab) {
    auto *item = group->panes->GetItem(tab->panel);
    item->SetFlag(wxEXPAND | wxLEFT | wxRIGHT | (group->compact ? wxBOTTOM : 0));
    item->SetBorder(group->frame->FromDIP(tab->appearance.border));
  }

  static void set_compact(const GroupPtr &group, bool compact) {
    group->compact = compact;
    if (group->selected) update_border(group, group->selected);
    group->status->Show(!compact || group->reconnect->IsShown() || group->cancel_text->IsShown());
    if (group->caption.compact) group->caption.compact(compact);
    if (auto *menu = group->frame->GetMenuBar()) menu->Check(compact_mode, compact);
    group->frame->Layout();
  }

  void select(const GroupPtr &group, const TabPtr &tab) {
    if (group->retired || group->closing || tab->group.lock() != group) return;
    group->selected = tab;
    group->strip->Show(group->tabs.size() > 1);
    for (const auto &item : group->tabs) {
      if (item->terminal) item->terminal->grouped = group->tabs.size() > 1;
      item->button->SetValue(item == tab);
      item->panel->Show(item == tab);
    }
    auto *window = group->frame;
    const auto &appearance = tab->appearance;
    if (group->caption.apply) group->caption.apply(appearance);
    const auto color = [](const std::optional<RgbColor> &value) {
      return value ? wxColour(value->red, value->green, value->blue) : wxNullColour;
    };
    const auto exterior = color(appearance.colors.exterior_background);
    window->SetBackgroundColour(exterior);
    // The RGBA top-level is cleared for translucent terminal cells. Keep
    // desktop pixels out of the status labels and tab strip.
    const auto chrome = exterior.IsOk() ? exterior : wxSystemSettings::GetColour(wxSYS_COLOUR_BTNFACE);
    group->status->SetBackgroundColour(chrome);
#ifdef __WXGTK__
    const auto foreground = appearance.colors.exterior_background ?
        color(contrasting_foreground(*appearance.colors.exterior_background)) : wxNullColour;
    for (auto *child : group->status->GetChildren())
      if (dynamic_cast<wxStaticText *>(child)) child->SetForegroundColour(foreground);
#endif
    group->strip->SetBackgroundColour(chrome);
    tab->panel->SetBackgroundColour(color(appearance.colors.background));
    update_border(group, tab);
    const auto &host = tab->terminal;
    for (const auto id : activity_indicator_ids) {
      auto &lamp = group->lamps[activity_indicator_index(id)];
      const bool visible = (!host || host->show_indicators) &&
          (!activity_indicator_is_serial_line(id) || (host && host->serial_session));
      group->status->GetSizer()->Show(lamp.column, visible);
      lamp.active = false;
      lamp.icon->SetBitmap(tab->custom_off.IsOk() ? tab->custom_off : group->off);
    }
    group->status->Layout();
    show_activity(tab);
    const bool live = tab->terminal && !tab->stopping;
    if (auto *menu = window->GetMenuBar()) {
      for (int id : {move_terminal, int(wxID_COPY), int(wxID_PASTE)}) menu->Enable(id, live);
      menu->Enable(next_tab, group->tabs.size() > 1);
      menu->SetLabel(move_terminal, move_label(group));
      if (is_remote(*tab)) menu->Enable(wxID_REFRESH, !tab->terminal && !tab->stopping);
    }
    if (group->caption.transfer)
      group->caption.transfer(live && (tab->terminal->send_text_file ||
          tab->terminal->show_files || tab->terminal->start_modem));
    window->Layout();
    if (!window->IsShown()) {
      window->Show();
#ifdef __WXGTK__
      refresh_wx_launcher_desktop_windows();
#endif
    }
    if (live) tab->terminal->focus();
    else if (tab->retry) tab->retry->SetFocus();
  }

#ifdef __WXGTK__
  static void update_tab_icon(const TabPtr &tab) {
    if (!tab->button) return;
    (void)tab->icon_load.cancel();
    const auto edge = tab->button->FromDIP(18);
    const auto &icon = tab->appearance.icon;
    tab->button->SetBitmap(wx_connection_thumbnail(icon, edge));
    if (!icon.starts_with("file:")) return;
    tab->icon_load = cardio::cancellation_source{};
    cardio::fire_and_forget(load_wx_connection_image(icon, tab->icon_load.get_cancellation(),
        [button = wxWeakRef<wxToggleButton>(tab->button), edge](const wxBitmap &bitmap, const wxString &) {
      if (button && bitmap.IsOk())
        button->SetBitmap(wxBitmap(bitmap.ConvertToImage().Scale(edge, edge, wxIMAGE_QUALITY_HIGH)));
    }));
  }
#endif

  void attach(const GroupPtr &group, const TabPtr &tab, std::size_t position) {
    position = std::min(position, group->tabs.size());
    group->tabs.insert(group->tabs.begin() + position, tab);
    tab->group = group;
    auto *row = tab->row = new wxPanel(group->strip);
    auto *line = new wxBoxSizer(wxHORIZONTAL);
    auto *button = new wxToggleButton(row, wxID_ANY, "");
    button->SetLabelText(tab->title.Left(24));
    button->SetToolTip(tab->title);
    button->Bind(wxEVT_TOGGLEBUTTON, [this, weak = std::weak_ptr<Tab>(tab)](wxCommandEvent &) {
      if (auto item = weak.lock()) {
        if (auto target = item->group.lock()) select(target, item);
      }
    });
    tab->button = button;
#ifdef __WXGTK__
    update_tab_icon(tab);
    drag_tab(*button, tab);
#endif
    auto *close = new wxButton(row, wxID_ANY, wxString::FromUTF8("×"),
                               wxDefaultPosition, wxDefaultSize, wxBU_EXACTFIT);
    close->SetToolTip(_("Close tab"));
    close->Hide();
    close->Bind(wxEVT_BUTTON, [this, weak = std::weak_ptr<Tab>(tab)](wxCommandEvent &) {
      const auto item = weak.lock();
      const auto group = item ? item->group.lock() : nullptr;
      if (group && !group->busy && !group->closing) close_tab(item);
    });
    // Child controls also receive leave events while moving within the row.
    // Keep the close target in place throughout a drag or a hover transition.
    const auto hover = [row, close](wxMouseEvent &event) {
      const bool inside = row->GetScreenRect().Contains(wxGetMousePosition());
      if (inside != close->IsShown()) {
        close->Show(inside);
        row->Layout();
      }
      event.Skip();
    };
    for (wxWindow *part : std::array<wxWindow *, 3>{row, button, close}) {
      part->Bind(wxEVT_ENTER_WINDOW, hover);
      part->Bind(wxEVT_LEAVE_WINDOW, hover);
    }
    line->Add(button, 1, wxEXPAND);
    line->Add(close, 0, wxEXPAND | wxRESERVE_SPACE_EVEN_IF_HIDDEN);
    row->SetSizer(line);
    group->strip->GetSizer()->Insert(position, row, 0, wxEXPAND);
    group->panes->Insert(1, tab->panel, 1, wxEXPAND);
  }

  void detach(const GroupPtr &group, const TabPtr &tab) {
    group->panes->Detach(tab->panel);
    group->strip->GetSizer()->Detach(tab->row);
    tab->row->Destroy();
    tab->row = nullptr;
    tab->button = nullptr;
    tab->group.reset();
    std::erase(group->tabs, tab);
    if (group->selected == tab) group->selected.reset();
    if (!group->tabs.empty()) select(group, group->selected ? group->selected : group->tabs.front());
  }

  void update_top_window() {
    if (launcher && groups.empty()) {
      SetTopWindow(launcher);
    }
  }

  void retire_empty_group(const GroupPtr &group) {
    if (!group->tabs.empty() || group->retired) return;
    group->retired = true;
    std::erase(groups, group);
#ifdef __WXGTK__
    if (groups.empty()) publish_terminal_dock_window(false);
#endif
    group->frame->Destroy();
#ifdef __WXGTK__
    refresh_wx_launcher_desktop_windows();
#endif
    if (!groups.empty()) SetTopWindow(groups.back()->frame);
    else update_top_window();
  }

  void remove_tab(const TabPtr &tab) {
    auto group = tab->group.lock();
    if (!group) return;
    if (tab->editor) tab->editor->Destroy();
    tab->panel->Hide();
    detach(group, tab);
    tab->panel->Destroy();
    retire_empty_group(group);
  }

  void close_tab(const TabPtr &tab) {
    if (tab->stopping) return;
    tab->stopping = true;
    if (tab->terminal) tab->terminal->stop();
    else remove_tab(tab);
  }

  void disconnected(const TabPtr &tab, const std::string &reason) {
    auto group = tab->group.lock();
    if (!group) return;
    tab->stopping = false;
    update_title(tab, _("Disconnected") + " - elder-terms");
    auto *panel = tab->panel;
    if (panel->GetSizer()) panel->GetSizer()->Clear(true);
    auto *content = new wxBoxSizer(wxVERTICAL);
    const auto gap = panel->FromDIP(12);
    auto *message = new wxStaticText(panel, wxID_ANY, reason.empty() ?
        _("The remote connection has closed.") : wxString::FromUTF8(reason));
    message->Wrap(group->frame->GetClientSize().x - 2 * gap);
    content->Add(message, 0, wxALL, gap);
    auto *button = new wxButton(panel, wxID_REFRESH, _("Reconnect"));
    tab->retry = button;
    button->Bind(wxEVT_BUTTON, [this, weak = std::weak_ptr<Tab>(tab)](wxCommandEvent &) {
      if (auto item = weak.lock()) retry(item);
    });
    content->Add(button, 0, wxLEFT | wxRIGHT, gap);
    panel->SetSizer(content);
    if (group->selected == tab) select(group, tab);
  }

  bool connect(const TabPtr &tab, std::span<const std::uint8_t> checkpoint = {}) {
    auto weak = std::weak_ptr<Tab>(tab);
    tab->terminal = create_terminal_host(*tab->panel, tab->source, [this, weak] {
      // The final I/O completion can still be using the host on its stack.
      CallAfter([this, weak] {
        const auto tab = weak.lock();
        if (!tab || !tab->terminal) return;
        const bool retained = static_cast<bool>(tab->terminal->reconnect);
        const auto reason = tab->terminal->disconnect_reason;
        tab->terminal.reset();
        if (!retained && is_remote(*tab) && !tab->stopping) disconnected(tab, reason);
        else remove_tab(tab);
      });
    }, checkpoint);
    if (!tab->terminal) return false;
#ifdef __WXGTK__
    if (tab->terminal->dock) accept_tabs(tab->terminal->dock->attachment, true);
#endif
    if (const auto *store = std::get_if<SettingsStore>(&tab->source))
      tab->terminal->configure_indicators(*store);
    update_appearance(tab);
    tab->terminal->signal = [weak](TerminalSignal signal) {
      if (auto item = weak.lock()) notify(item, signal);
    };
    tab->terminal->title_changed = [weak](const std::string &title) {
      if (auto item = weak.lock()) update_title(item, wxString::FromUTF8(title));
    };
    return true;
  }

  static void update_appearance(const TabPtr &tab) {
    tab->appearance = tab->terminal->frame_settings;
#ifdef __WXGTK__
    update_tab_icon(tab);
    if (const auto profile = terminal_connection_profile(tab->terminal->settings)) {
      auto name = wxString::FromUTF8(profile->name);
      if ((name.empty() || name == "elder-terms") && !tab->profile_path.empty())
        name = wxString::FromUTF8(tab->profile_path.stem().string());
      tab->identity = name + " | " + wxString::FromUTF8(terminal_session_detail(*profile));
    }
#endif
    const auto tinted = [](const std::optional<RgbColor> &color) {
      // Both custom states use the brighter template, just as in the GTK view.
      return color ? lamp("green-on.png", color) : wxBitmapBundle{};
    };
    tab->custom_on = tinted(tab->terminal->on_color);
    tab->custom_off = tinted(tab->terminal->off_color);
  }

#ifdef __WXGTK__
  void edit_settings(const GroupPtr &group, const TabPtr &tab) {
    if (!tab->terminal || !tab->terminal->apply_settings) return;
    if (tab->editor && !tab->editor->IsBeingDeleted()) {
      tab->editor->Raise();
      return;
    }
    tab->editor = show_runtime_editor({*group->frame, tab->terminal->settings, tab->profile_path,
      [this, weak = std::weak_ptr<Tab>(tab)](const SettingsStore &candidate, bool save) -> std::string {
        auto item = weak.lock();
        if (!item || item->stopping || !item->terminal) return "Terminal closed";
        auto owner = item->group.lock();
        if (!owner || owner->closing) return "Terminal closed";
        auto &host = *item->terminal;
        const auto previous = host.settings;
        if (!host.apply_settings(candidate)) {
          host.apply_settings(previous);
          return "Failed to apply terminal settings";
        }
        if (save) {
          const auto result = save_settings(candidate, item->profile_path);
          if (!result.saved) {
            host.apply_settings(previous);
            return result.warnings.empty() ? "Failed to save connection" : result.warnings.front();
          }
        }
        if (auto *profile = std::get_if<RemoteConnectionProfile>(&item->source))
          profile->draft = std::make_shared<const SettingsStore>(candidate);
        else item->source = candidate;
        const bool previous_compact = item->appearance.compact;
        update_appearance(item);
        if (owner->selected == item) {
          if (previous_compact != item->appearance.compact) set_compact(owner, item->appearance.compact);
          select(owner, item);
        }
        return {};
      }});
  }
#endif

  void retry(const TabPtr &tab) {
    if (tab->stopping) return;
    if (auto *host = tab->terminal.get()) {
      if (!host->disconnect_reason.empty() && host->reconnect && host->reconnect()) host->focus();
      return;
    }
    if (!tab->retry) return;
    auto group = tab->group.lock();
    if (!group) return;
    auto *previous = tab->panel;
    tab->panel = new wxPanel(group->frame, wxID_ANY, wxDefaultPosition, wxDefaultSize, 0);
    if (!connect(tab)) {
      tab->panel->Destroy();
      tab->panel = previous;
      disconnected(tab, "Cannot reopen the connection. Check the saved settings.");
      return;
    }
    tab->retry = nullptr;
    group->panes->Replace(previous, tab->panel);
    previous->Destroy();
    update_title(tab, "elder-terms");
    select(group, tab);
  }

  static wxString move_label(const GroupPtr &group) {
    return group->tabs.size() == 1 && !group->origin.expired() ?
        _("&Return to previous window") : _("&Move to new window");
  }

  void popup(const GroupPtr &group, const TabPtr &tab, int which) {
    auto *host = tab->terminal.get();
    const bool live = host && !tab->stopping;
    wxMenu menu;
    const auto paste_item = [&](const wxString &label) {
      auto *item = menu.Append(wxID_PASTE, label + "\tCtrl+Shift+V");
      item->Enable(live && !host->check_paste);
      if (live && host->check_paste) {
        host->check_paste([target = wxWeakRef<wxMenu>(&menu)](bool available) {
          if (target) target->Enable(wxID_PASTE, available);
        });
      }
    };
    if (which == context_menu) {
      if (!live) return;
      menu.Append(wxID_COPY, wx_menu_label(_("Copy"), 'C') + "\tCtrl+Shift+C")->Enable(!host->can_copy || host->can_copy());
      if (host->copy_link) menu.Append(copy_link, wx_menu_label(_("Copy Link"), 'L'));
      paste_item(wx_menu_label(_("Paste"), 'P'));
      menu.AppendSeparator();
      menu.Append(send_break, wx_menu_label(_("Send BREAK"), 'B'))->Enable(host->can_break && host->can_break());
    } else if (which == transfer_menu) {
      if (!live || (!host->send_text_file && !host->show_files && !host->start_modem)) return;
      if (host->send_text_file) menu.Append(send_text_file, _("Text (Send)"))->Enable(host->connected);
      if (host->send_text_file && is_remote(*tab) && (host->show_files || host->start_modem))
        menu.AppendSeparator();
      if (is_remote(*tab) && host->start_modem) {
        const auto add_mode = [&](int mode, const char *label) {
          menu.Append(modem_mode_base + mode, wxGetTranslation(wxString::FromUTF8(label)))->Enable(host->connected && !host->sending_text);
        };
        add_mode(2, "ZMODEM (send)");
        add_mode(1, "YMODEM (send)");
        add_mode(7, "XMODEM 1K (send)");
        add_mode(0, "XMODEM (send)");
        menu.AppendSeparator();
        add_mode(5, "ZMODEM (receive)");
        add_mode(8, "YMODEM-g (receive)");
        add_mode(4, "YMODEM (receive)");
        add_mode(6, "XMODEM CRC (receive)");
        add_mode(3, "XMODEM (receive)");
        menu.AppendSeparator();
        menu.Append(open_modem, _("Modem transfer...\tCtrl+Shift+M"))->Enable(host->connected && !host->sending_text);
      }
      if (host->show_files) menu.Append(open_files, _("SFTP") + "\tCtrl+Shift+F");
#ifdef __WXGTK__
      if (host->toggle_log) {
        menu.AppendSeparator();
        menu.AppendCheckItem(toggle_logging, _("Log recording"))->Check(terminal_log_settings(host->settings).enabled);
      }
#endif
    } else {
      menu.Append(new_tab, _("&New tab with this connection\tCtrl+Shift+T"));
      menu.Append(next_tab, _("Next tab (Ctrl+Tab)"))->Enable(group->tabs.size() > 1);
      menu.Append(move_terminal, move_label(group))->Enable(live && allows_docking(group));
      menu.AppendCheckItem(compact_mode, wx_menu_label(_("Compact mode"), 'C'))->Check(group->compact);
      if (live && allows_docking(group) && std::any_of(groups.begin(), groups.end(),
            [&](const auto &other) { return other != group && allows_docking(other); }))
        menu.Append(join_window, _("Move to window..."));
      menu.AppendSeparator();
      menu.Append(wxID_ZOOM_IN, _("Zoom in"))->Enable(live);
      menu.Append(wxID_ZOOM_OUT, _("Zoom out"))->Enable(live);
      menu.Append(wxID_COPY, _("Copy") + "\tCtrl+Shift+C")->Enable(live && (!host->can_copy || host->can_copy()));
      paste_item(_("Paste"));
      if (is_remote(*tab) || (host && host->reconnect))
        menu.Append(wxID_REFRESH, _("Reconnect") + "\tCtrl+Shift+R")->Enable(!tab->stopping &&
            (!host || (host->reconnect && !host->disconnect_reason.empty())));
      menu.AppendSeparator();
#ifdef __WXGTK__
      if (live && host->toggle_log)
        menu.AppendCheckItem(toggle_logging, wx_menu_label(_("Log recording"), 'L'))->Check(terminal_log_settings(host->settings).enabled);
      menu.Append(wxID_PREFERENCES, _("Settings") + "\tCtrl+,")->Enable(live && host->apply_settings);
#endif
      menu.Append(wxID_ABOUT, _("About elder-terms"));
      menu.Append(wxID_CLOSE, _("Close tab\tCtrl+Shift+W"));
    }
    const int choice = group->frame->GetPopupMenuSelectionFromUser(menu);
    // A remote session may have ended while the popup ran its nested loop.
    if (group->retired || group->closing || group->selected != tab || tab->stopping) return;
    if (tab->terminal) tab->terminal->focus();
    if (choice != wxID_NONE) {
      wxCommandEvent selected(wxEVT_MENU, choice);
      command(group, selected);
    }
  }

  static bool allows_docking(const GroupPtr &group) {
    if (!group || group->closing || group->retired || group->busy) return false;
#ifdef __WXGTK__
    for (const auto &item : group->tabs)
      if (!item->terminal || item->stopping || !terminal_docking_enabled(item->terminal->settings))
        return false;
#endif
    return true;
  }

  void tab_command(const GroupPtr &group, const TabPtr &tab, TerminalTabCommand action) {
    const auto count = static_cast<int>(group->tabs.size());
    if (count < 2) return;
    if (action == TerminalTabCommand::undock) {
      if (allows_docking(group)) move(group, tab);
      return;
    }
    const int position = std::find(group->tabs.begin(), group->tabs.end(), tab) - group->tabs.begin();
    const int target = position + (action == TerminalTabCommand::move_up ||
                                   action == TerminalTabCommand::previous ? -1 : 1);
    if (action == TerminalTabCommand::previous || action == TerminalTabCommand::next) {
      select(group, group->tabs[(target + count) % count]);
    } else if (target >= 0 && target < count) {
      std::swap(group->tabs[position], group->tabs[target]);
      auto *layout = group->strip->GetSizer();
      layout->Detach(tab->row);
      layout->Insert(target, tab->row, 0, wxEXPAND);
      group->strip->Layout();
    }
  }

  void command(const GroupPtr &group, wxCommandEvent &event) {
    if (group->closing || group->retired || group->busy) return;
    const auto tab = group->selected;
    if (!tab) return;
    const auto id = event.GetId();
    if (id == context_menu || id == application_menu || id == transfer_menu) {
      popup(group, tab, id);
      return;
    }
    if (id == wxID_ABOUT) {
      wxString description = _("A terminal application inspired by personal computing in the 1990s.");
#ifdef __WXGTK__
      description += "\n" + wxString::Format(_("Version %s"), ELDER_TERMS_APPLICATION_VERSION);
      if (tab->terminal && tab->terminal->renderer_status)
        description += "\n" + wxString::FromUTF8(tab->terminal->renderer_status());
#endif
      wxMessageBox(description, _("About elder-terms"), wxOK | wxICON_INFORMATION, group->frame);
      return;
    }
    if (id == compact_mode) {
      set_compact(group, !group->compact);
#ifdef __WXGTK__
      // Keep the manual change in the live profile until the user chooses Save.
      if (tab->terminal) {
        set_explicit_setting_value(&tab->terminal->settings, general_compact_mode_setting_key(), group->compact);
        tab->terminal->frame_settings.compact = tab->appearance.compact = group->compact;
      }
#endif
      return;
    }
    if (id == next_tab) { tab_command(group, tab, TerminalTabCommand::next); return; }
    if (id >= tab_key_base && id <= tab_key_base + static_cast<int>(TerminalTabCommand::next)) {
      tab_command(group, tab, static_cast<TerminalTabCommand>(id - tab_key_base));
      return;
    }
    if (tab->stopping) return;
#ifdef __WXGTK__
    if (id == toggle_logging && tab->terminal && tab->terminal->toggle_log) {
      tab->terminal->toggle_log(!terminal_log_settings(tab->terminal->settings).enabled);
      return;
    }
    if (id == wxID_PREFERENCES) { edit_settings(group, tab); return; }
#endif
    if (id == new_tab) {
      if (allows_docking(group)) add_tab(group, tab->source, tab->profile_path);
      else open_terminal(tab->source, tab->profile_path);
      return;
    }
    if (id == wxID_CLOSE) { close_tab(tab); return; }
    if (id == wxID_REFRESH) { retry(tab); return; }
    if (!tab->terminal) return;
    if (id >= modem_mode_base && id < modem_mode_base + 9 && is_remote(*tab)) {
      show_wx_modem_transfer_dialog(*tab->terminal, id - modem_mode_base);
      return;
    }
    switch (id) {
      case join_window: choose_destination(group, tab); break;
      case move_terminal: if (allows_docking(group)) move(group, tab); break;
      case send_text_file:
        if (tab->terminal->send_text_file) choose_wx_terminal_text_file(*group->frame, *tab->terminal);
        break;
      case open_modem:
        if (is_remote(*tab)) modem_transfer(tab);
        break;
      case open_files:
        if (tab->terminal->show_files) tab->terminal->show_files();
        break;
      case copy_link:
        if (tab->terminal->copy_link) tab->terminal->copy_link();
        break;
      case send_break:
        if (tab->terminal->send_break) tab->terminal->send_break();
        break;
      case wxID_COPY: tab->terminal->copy(); break;
      case wxID_PASTE: tab->terminal->paste(); break;
      case wxID_ZOOM_IN:
      case wxID_ZOOM_OUT:
        if (tab->terminal->zoom) tab->terminal->zoom(id == wxID_ZOOM_IN);
        break;
      default: event.Skip(); break;
    }
  }

  static wxBitmapBundle lamp(const wxString &file, const std::optional<RgbColor> &color = {}) {
    if (!wxImage::FindHandler(wxBITMAP_TYPE_PNG)) wxImage::AddHandler(new wxPNGHandler());
    const auto directory = wxFileName(wxStandardPaths::Get().GetExecutablePath()).GetPath();
    const wxImage image(wxFileName(directory, file).GetFullPath(), wxBITMAP_TYPE_PNG);
    if (!image.IsOk()) return {};
    if (color) tint_indicator(image.GetData(), image.GetWidth(), image.GetHeight(),
                              image.GetWidth() * 3, 3, *color);
    return wxBitmapBundle::FromBitmaps(
        wxBitmap(image.Scale(18, 18, wxIMAGE_QUALITY_HIGH)),
        wxBitmap(image.Scale(36, 36, wxIMAGE_QUALITY_HIGH)));
  }

  void create_status(const GroupPtr &group) {
    auto *bar = new wxPanel(group->frame, wxID_ANY, wxDefaultPosition, wxDefaultSize, 0);
    group->status = bar;
    group->off = lamp("green-off.png");
    group->on = lamp("green-on.png");
    auto *row = new wxBoxSizer(wxHORIZONTAL);
    bar->SetSizer(row);
    group->message = new wxStaticText(bar, wxID_ANY, wxString(),
        wxDefaultPosition, wxDefaultSize, wxST_ELLIPSIZE_END | wxST_NO_AUTORESIZE);
    row->Add(group->message, 1, wxLEFT | wxALIGN_CENTER_VERTICAL, bar->FromDIP(8));
    group->reconnect = new wxButton(bar, wxID_REFRESH, _("Reconnect"));
    group->reconnect->Bind(wxEVT_BUTTON, [this, weak = std::weak_ptr<Group>(group)](wxCommandEvent &) {
      if (auto target = weak.lock(); target && target->selected) retry(target->selected);
    });
    row->Add(group->reconnect, 0, wxALIGN_CENTER_VERTICAL);
    group->reconnect->Hide();
    group->cancel_text = new wxButton(bar, wxID_CANCEL, _("Cancel"));
    group->cancel_text->Bind(wxEVT_BUTTON, [weak = std::weak_ptr<Group>(group)](wxCommandEvent &) {
      if (auto owner = weak.lock(); owner && owner->selected && owner->selected->terminal) {
        auto &host = *owner->selected->terminal;
        if (host.sending_text && host.cancel_modem) host.cancel_modem();
      }
    });
    row->Add(group->cancel_text, 0, wxALIGN_CENTER_VERTICAL);
    group->cancel_text->Hide();
    auto font = bar->GetFont();
    font.Scale(0.75f);
    for (const auto id : activity_indicator_ids) {
      auto &led = group->lamps[activity_indicator_index(id)];
      led.column = new wxBoxSizer(wxVERTICAL);
      led.column->SetMinSize(bar->FromDIP(20), -1);
      led.icon = new wxStaticBitmap(bar, wxID_ANY, group->off);
      auto *label = new wxStaticText(bar, wxID_ANY, activity_indicator_label(id));
      label->SetFont(font);
      led.column->Add(led.icon, 0, wxALIGN_CENTER_HORIZONTAL);
      led.column->Add(label, 0, wxALIGN_CENTER_HORIZONTAL);
      row->Add(led.column, 0, wxALIGN_CENTER_VERTICAL | wxLEFT, bar->FromDIP(6));
      if (activity_indicator_is_serial_line(id)) row->Hide(led.column);
    }
    row->AddSpacer(bar->FromDIP(8));
    group->frame->GetSizer()->Add(bar, 0, wxEXPAND | wxTOP | wxBOTTOM, bar->FromDIP(2));
  }

  GroupPtr create_frame(bool remote) {
    auto group = std::make_shared<Group>();
    auto *window = new wxFrame(nullptr, wxID_ANY, wxString());
    group->frame = window;
    window->SetName("elder-terms-terminal");
    group->caption = create_terminal_caption(*window);
#ifdef __WXGTK__
    enable_docking(group);
#endif
    window->SetSizer(new wxBoxSizer(wxVERTICAL));
    group->strip = new wxPanel(window);
    group->panes = new wxBoxSizer(wxHORIZONTAL);
    window->GetSizer()->Add(group->panes, 1, wxEXPAND);
    group->strip->SetSizer(new wxBoxSizer(wxVERTICAL));
    group->strip->Hide();
    group->panes->Add(group->strip, 0, wxEXPAND);
    create_status(group);
#ifdef __WXGTK__
    // Keep window shortcuts available to native inputs and disconnected tabs
    // that have no boxrig key router.
    const wxAcceleratorEntry shortcuts[] = {
        {wxACCEL_CTRL, ',', wxID_PREFERENCES},
        {wxACCEL_CTRL | wxACCEL_SHIFT, 'W', wxID_CLOSE},
        {wxACCEL_CTRL | wxACCEL_SHIFT, 'T', new_tab},
        {wxACCEL_CTRL | wxACCEL_SHIFT, 'R', wxID_REFRESH},
    };
    (void)remote;
    window->SetAcceleratorTable(wxAcceleratorTable(std::size(shortcuts), shortcuts));
#else
    auto *menu = new wxMenu();
    menu->Append(new_tab, _("New tab with this connection\tCtrl+Shift+T"));
    // GTK does not accept Tab as a menu accelerator. The focused terminal
    // routes it directly through route_terminal_shortcut on both desktops.
    menu->Append(next_tab, _("Next tab (Ctrl+Tab)"));
    menu->Append(move_terminal, _("Move to new window"));
    menu->AppendCheckItem(compact_mode, _("Compact mode"));
    menu->Append(join_window, _("Move to window..."));
    menu->Append(wxID_COPY, _("Copy\tCtrl+Shift+C"));
    menu->Append(wxID_PASTE, _("Paste\tCtrl+Shift+V"));
    menu->Append(open_modem, _("Modem transfer...\tCtrl+Shift+M"));
    menu->Append(send_text_file, _("Text (Send)"));
    window->Bind(wxEVT_UPDATE_UI, [group](wxUpdateUIEvent &event) {
      auto tab = group->selected;
      event.Enable(tab && !tab->stopping && tab->terminal && tab->terminal->start_modem);
    }, open_modem);
    if (remote) {
      menu->Append(open_files, _("Open SFTP\tCtrl+Shift+F"));
      window->Bind(wxEVT_UPDATE_UI, [group](wxUpdateUIEvent &event) {
        auto tab = group->selected;
        event.Enable(tab && !tab->stopping && tab->terminal && tab->terminal->show_files);
      }, open_files);
      menu->Append(wxID_REFRESH, _("Reconnect\tCtrl+Shift+R"))->Enable(false);
    }
    menu->Append(wxID_CLOSE, _("Close tab\tCtrl+Shift+W"));
    auto *bar = new wxMenuBar();
    bar->Append(menu, _("Terminal"));
    window->SetMenuBar(bar);
#endif
    window->Bind(wxEVT_MENU, [this, group](wxCommandEvent &event) { command(group, event); });
    window->Bind(wxEVT_CLOSE_WINDOW, [this, group](wxCloseEvent &) {
      if (group->closing || group->retired || group->busy) return;
      group->closing = true;
      const auto tabs = group->tabs;
      for (const auto &tab : tabs) close_tab(tab);
      retire_empty_group(group);
    });
    groups.push_back(group);
    return group;
  }

#ifdef __WXGTK__
  bool external_peers = false;
  std::shared_ptr<TerminalDispatcher> dock_dispatcher;

  GroupPtr dock_window(guint32 id) const {
    for (const auto &group : groups)
      if (id && titlebar_dock_window_id(GTK_WIDGET(group->frame->GetHandle())) == id) return group;
    return {};
  }

  static bool transferable(const TabPtr &tab) {
    if (!tab || !tab->terminal || tab->editor || tab->stopping) return false;
    const auto &host = *tab->terminal;
    return host.connected && host.dock && !host.dock->paused && !host.sending_text &&
        (!host.can_copy || !host.can_copy());
  }

  static cardio::promise<void> keep_converter(std::shared_ptr<cardio::promise<void>> job) {
    WxDockLifetime keep;
    co_await *job;
  }

  static cardio::promise<void> commit_dock(TabPtr tab) {
    WxDockLifetime keep;
    auto &host = *tab->terminal;
    auto *connection = terminal_runtime_connection(host.dock->runtime);
    if (!is_remote(*tab)) {
      auto *reaper = terminal_connection_commit_local_handoff(connection);
      host.stop();
      if (reaper) {
        co_await terminal_local_child_reaper_wait(reaper);
        destroy_terminal_local_child_reaper(reaper);
      }
    } else {
      auto *origin = co_await terminal_connection_commit_transport_handoff(connection);
      host.stop();
      if (origin) {
        co_await terminal_transport_origin_wait(origin);
        destroy_terminal_transport_origin(origin);
      }
    }
  }

  static cardio::promise<DockPrepared> prepare_dock(std::vector<TabPtr> tabs, unsigned active) {
    DockPrepared result;
    if (tabs.empty() || !std::ranges::all_of(tabs, transferable)) co_return result;
    const auto group = tabs.front()->group.lock();
    if (!allows_docking(group) || group->busy) co_return result;
    for (const auto &tab : tabs) if (tab->group.lock() != group) co_return result;
    group->busy = true;
    auto finish = [group, tabs](bool commit) {
      group->busy = false;
      for (const auto &tab : tabs) {
        auto &dock = *tab->terminal->dock;
        if (!dock.paused) continue;
        if (commit) {
          tab->stopping = true;
          cardio::fire_and_forget(commit_dock(tab));
        } else {
          auto *connection = terminal_runtime_connection(dock.runtime);
          if (is_remote(*tab)) terminal_connection_rollback_transport_handoff(connection);
          else terminal_connection_rollback_local_handoff(connection);
          dock.restore_links();
          dock.paused = false;
          terminal_runtime_request_input_enabled(dock.runtime, true);
        }
      }
    };
    result.batch.active = active;
    try {
      for (const auto &tab : tabs) {
        const auto &host = *tab->terminal;
        auto &dock = *host.dock;
        dock.paused = true;
        // The recognizer holds references into the view. Like the GTK host,
        // release it before asking boxrig for a portable checkpoint.
        terminal_runtime_set_hyperlink_rules(dock.runtime, false, {}, {});
        const auto profile = terminal_connection_profile(host.settings);
        DockPageImage page{tab->id, tab->profile_path.string(), {}, tab->title.utf8_string(), {},
            snapshot_connection_settings(host.settings), {}, {}, {}, false, -1, -1, {}, 0, 0, 0, {}};
        if (!profile || !co_await prepare_terminal_dock_page(result.batch, page, dock.runtime, dock.log,
                *profile, [](auto job) { cardio::fire_and_forget(keep_converter(std::move(job))); })) {
          finish(false);
          co_return result;
        }
        result.batch.pages.push_back(std::move(page));
      }
      result.finish = finish;
    } catch (...) {
      finish(false);
      throw;
    }
    co_return result;
  }

  static std::string offer_dock(const GroupPtr &group, const TabPtr &only) {
    std::vector<std::weak_ptr<Tab>> pages;
    unsigned active = 0;
    for (const auto &tab : group->tabs) {
      if (only && only != tab) continue;
      if (tab == group->selected) active = pages.size();
      pages.emplace_back(tab);
    }
    return terminal_dock_offer([pages, active] {
      std::vector<TabPtr> tabs;
      for (const auto &page : pages) tabs.push_back(page.lock());
      return prepare_dock(std::move(tabs), active);
    });
  }

  DockDecision stage_dock(const GroupPtr &group, const DockBatch &batch) {
    if (!allows_docking(group) || group->busy) return {};
    struct Page {
      TabPtr tab;
      std::shared_ptr<WxDockImport> incoming;
    };
    std::vector<Page> staged;
    // The existing selection remains active until the source acknowledges
    // the complete batch. No connection is started while creating the panels.
    group->busy = true;
    for (const auto &image : batch.pages) {
      if (image.checkpoint.empty() || !image.capacity || image.capacity > 1024 * 1024 ||
          !image.chunk || image.encoding.empty()) break;
      SettingsLoadOptions options{.config_path = std::nullopt, .startup_config_path = std::nullopt,
          .global_config_path = default_global_config_path()};
      if (!image.config.empty()) options.config_path = image.config;
      if (!image.startup.empty()) options.startup_config_path = image.startup;
      auto resolved = restore_connection_settings(options, image.settings, 12.0);
      if (!resolved.loaded || !settings_theme_is_resolved(resolved.store) ||
          !terminal_docking_enabled(resolved.store)) break;
      const auto profile = terminal_connection_profile(resolved.store);
      if (!profile || (profile->kind == TerminalConnectionKind::local_shell) != (image.child != 0)) break;
      auto incoming = std::make_shared<WxDockImport>();
      if (!incoming->stage(batch, image)) break;
      auto tab = make_tab(group, image.config);
      tab->id = image.id;
      tab->title = wxString::FromUTF8(image.title);
      if (image.child) tab->source = std::move(resolved.store);
      else tab->source = RemoteConnectionProfile{image.config, {}, default_global_config_path(),
          std::make_shared<const SettingsStore>(std::move(resolved.store))};
      tab->panel->Hide();
      if (!connect(tab, image.checkpoint) || !tab->terminal->dock) {
        tab->terminal.reset();
        tab->panel->Destroy();
        break;
      }
      staged.push_back({std::move(tab), std::move(incoming)});
    }
    auto finish = [this, group, staged, active = batch.active](bool commit) {
      TabPtr selected;
      for (std::size_t i = 0; i < staged.size(); ++i) {
        auto &page = staged[i];
        const auto &tab = page.tab;
        if (commit && page.incoming->resume(*tab->terminal->dock)) {
          attach(group, tab, group->tabs.size());
          if (!selected || i == active) selected = tab;
        } else {
          tab->terminal.reset();
          tab->panel->Destroy();
        }
      }
      group->busy = false;
      if (selected) {
        select(group, selected);
        group->frame->Raise();
      }
    };
    if (staged.size() != batch.pages.size()) {
      finish(false);
      return {};
    }
    return finish;
  }

  cardio::promise<void> receive_dock(GroupPtr group, std::string token) {
    if (!co_await terminal_dock_receive(std::move(token),
            [this, group](const DockBatch &batch) { return stage_dock(group, batch); }))
      std::fputs("Terminal window move was not accepted\n", stderr);
  }

  static GtkTargetEntry *drag_format() {
    static GtkTargetEntry type{const_cast<char *>("application/x-elder-terms-terminal-tabs"), 0, 0};
    return &type;
  }

  static void drag_tab(wxToggleButton &button, const TabPtr &tab) {
    auto *widget = GTK_WIDGET(button.GetHandle());
    gtk_drag_source_set(widget, GDK_BUTTON1_MASK, drag_format(), 1, GDK_ACTION_COPY);
    auto *reference = new std::weak_ptr<Tab>(tab);
    g_object_set_data_full(G_OBJECT(widget), "wx-terminal-tab", reference, +[](gpointer data) {
      delete static_cast<std::weak_ptr<Tab> *>(data);
    });
    g_signal_connect(widget, "drag-data-get", G_CALLBACK(+[](GtkWidget *, GdkDragContext *,
        GtkSelectionData *selection, guint, guint, gpointer data) {
      const auto page = static_cast<std::weak_ptr<Tab> *>(data)->lock();
      auto source = page ? page->group.lock() : nullptr;
      if (!allows_docking(source)) return;
      const auto token = offer_dock(source, page);
      gtk_selection_data_set(selection, gtk_selection_data_get_target(selection), 8,
          reinterpret_cast<const guchar *>(token.data()), token.size());
    }), reference);
  }

  static void accept_tabs(GtkWidget *widget, bool files) {
    // Only the handoff acknowledgement releases a page, never GTK's
    // automatic delete-after-move. File drops must always leave originals intact.
    gtk_drag_dest_set(widget, GTK_DEST_DEFAULT_ALL, drag_format(), 1, GDK_ACTION_COPY);
    if (files) gtk_drag_dest_add_uri_targets(widget);
    g_signal_connect(widget, "drag-data-received", G_CALLBACK(+[](GtkWidget *widget, GdkDragContext *drag,
        gint, gint y, GtkSelectionData *selection, guint, guint, gpointer) {
      if (gtk_selection_data_get_target(selection) != gdk_atom_intern_static_string(drag_format()->target)) return;
      auto *app = static_cast<TerminalApp *>(wxTheApp);
      auto *frame = gtk_widget_get_toplevel(widget);
      const auto found = std::find_if(app->groups.begin(), app->groups.end(),
          [frame](const auto &item) { return item->frame->GetHandle() == frame; });
      if (found == app->groups.end() || !allows_docking(*found)) return;
      auto target = *found;
      if (auto *widget = gtk_drag_get_source_widget(drag)) {
        auto *reference = static_cast<std::weak_ptr<Tab> *>(g_object_get_data(G_OBJECT(widget), "wx-terminal-tab"));
        const auto tab = reference ? reference->lock() : nullptr;
        if (!tab) return;
        // Complete GTK's drag before changing parents or destroying its source button.
        app->CallAfter([app, tab, target, y] {
          auto source = tab->group.lock();
          if (!allows_docking(source) || !allows_docking(target)) return;
          if (source != target) {
            app->move(source, tab, target);
            return;
          }
          auto index = std::find(source->tabs.begin(), source->tabs.end(), tab) - source->tabs.begin();
          if (const auto height = tab->button->GetSize().GetHeight(); height > 0) {
            const auto wanted = std::clamp(y / height, 0, static_cast<int>(source->tabs.size()) - 1);
            while (index < wanted) { app->tab_command(source, tab, TerminalTabCommand::move_down); ++index; }
            while (index > wanted) { app->tab_command(source, tab, TerminalTabCommand::move_up); --index; }
          }
          app->select(source, tab);
        });
      } else {
        const auto size = gtk_selection_data_get_length(selection);
        if (size <= 0 || size > 256) return;
        std::string token(reinterpret_cast<const char *>(gtk_selection_data_get_data(selection)), size);
        cardio::fire_and_forget(app->receive_dock(target, std::move(token)));
      }
    }), nullptr);
  }

  void enable_docking(const GroupPtr &group) {
    accept_tabs(GTK_WIDGET(group->frame->GetHandle()), false);
    if (!dock_dispatcher) {
      dock_dispatcher = terminal_dispatcher();
      initialize_terminal_dock_bus({
          [this](bool available) { external_peers = available; },
          [this](guint32 xid) { return allows_docking(dock_window(xid)); },
          [this](guint32 xid, const std::string &offer) {
            auto target = dock_window(xid);
            if (!allows_docking(target)) return false;
            cardio::fire_and_forget(receive_dock(target, offer));
            return true;
          }});
    }
    auto *bus = terminal_dock_connection();
    publish_terminal_dock_window(true);
    install_titlebar_dock(GTK_WIDGET(group->frame->GetHandle()),
        bus ? g_dbus_connection_get_unique_name(bus) : nullptr,
        [this, group] { return allows_docking(group) && (external_peers || groups.size() > 1); },
        [this, group](const std::string &peer, guint32 xid, DockDecision ready) {
          if (!allows_docking(group)) { ready(false); return; }
          if (auto target = dock_window(xid)) ready(target != group && allows_docking(target));
          else if (std::ranges::all_of(group->tabs, transferable))
            probe_terminal_window_drop(peer, xid, std::move(ready));
          else ready(false);
        },
        [this, group](const std::string &peer, guint32 xid) {
          if (!allows_docking(group)) return;
          if (auto target = dock_window(xid)) {
            if (target == group || !allows_docking(target)) return;
            const auto tabs = group->tabs;
            const auto selected = group->selected;
            for (const auto &tab : tabs) move(group, tab, target);
            if (selected && selected->group.lock() == target) select(target, selected);
          } else if (!peer.empty()) {
            send_terminal_window_drop(peer, xid, offer_dock(group, {}));
          }
        });
  }
#endif

  void choose_destination(const GroupPtr &group, const TabPtr &tab) {
    if (!allows_docking(group)) return;
    std::vector<GroupPtr> candidates;
    wxArrayString labels;
    for (const auto &target : groups) {
      if (target == group || !target->selected || !allows_docking(target)) continue;
      candidates.push_back(target);
      labels.Add(wxString::Format("%zu. ", candidates.size()) + target->frame->GetTitle());
    }
    if (candidates.empty()) return;
    GroupPtr target;
    {
      wxSingleChoiceDialog dialog(group->frame, _("Select a destination window"), _("Move to window"), labels);
      // With just one choice the GTK scrollbar still needs its minimum height.
      dialog.SetClientSize(dialog.FromDIP(wxSize(420, 260)));
      dialog.Layout();
      if (dialog.ShowModal() != wxID_OK || dialog.GetSelection() == wxNOT_FOUND) return;
      target = candidates.at(dialog.GetSelection());
    }
    // Both sessions can end or change their permissions while the dialog is open.
    if (tab->group.lock() == group && allows_docking(group) && allows_docking(target))
      move(group, tab, target);
  }

  void move(const GroupPtr &group, const TabPtr &tab, GroupPtr destination = {}) {
    const auto index = destination ? destination->tabs.size() : group->original_index;
    if (!destination && group->tabs.size() == 1) destination = group->origin.lock();
    if (!allows_docking(destination)) {
      destination = create_frame(is_remote(*tab));
      if (group->tabs.size() > 1) {
        destination->origin = group;
        destination->original_index = std::find(group->tabs.begin(), group->tabs.end(), tab) - group->tabs.begin();
      }
      auto *next = destination->frame;
      if (group->compact) set_compact(destination, true);
      next->SetClientSize(next->FromDIP(group->frame->ToDIP(group->frame->GetClientSize())));
    }
    auto *panel = tab->panel;
    // Keep the previous parent alive until the native move has succeeded.
    if (!panel->Reparent(destination->frame)) {
      retire_empty_group(destination);
      tab->terminal->focus();
      return;
    }
    if (!tab->terminal->moved()) {
      if (panel->Reparent(group->frame)) {
        if (!tab->terminal->moved()) std::fputs("Cannot restore terminal layout\n", stderr);
        retire_empty_group(destination);
        group->frame->Layout();
        tab->terminal->focus();
        return;
      }
      // The panel still belongs to the destination. Destroying it would also
      // destroy the live native control. Keep it and allow a further move.
      std::fputs("Cannot return terminal to its previous window\n", stderr);
    }
    detach(group, tab);
    attach(destination, tab, index);
    retire_empty_group(group);
    SetTopWindow(destination->frame);
    select(destination, tab);
    destination->frame->Raise();
  }

  TabPtr make_tab(const GroupPtr &group, const std::filesystem::path &path) {
    auto tab = std::make_shared<Tab>();
    tab->profile_path = path;
    tab->notifications.Bind(wxEVT_TIMER, [weak = std::weak_ptr<Tab>(tab)](wxTimerEvent &) {
      if (auto item = weak.lock()) {
        item->sent = item->received = item->bell = false;
        show_activity(item);
      }
    });
    // Native terminal controls own Tab and Return, including IME commits.
    tab->panel = new wxPanel(group->frame, wxID_ANY, wxDefaultPosition, wxDefaultSize, 0);
    return tab;
  }

  bool add_tab(const GroupPtr &group, const TerminalSource &source, const std::filesystem::path &path) {
    auto tab = make_tab(group, path);
    tab->source = source;
    attach(group, tab, group->tabs.size());
    if (!connect(tab)) {
      remove_tab(tab);
      return false;
    }
    if (group->tabs.size() == 1 && tab->appearance.compact) set_compact(group, true);
    select(group, tab);
    return true;
  }

  bool open_terminal(const TerminalSource &source, const std::filesystem::path &path = {}) {
    const auto *profile = std::get_if<RemoteConnectionProfile>(&source);
    if (profile) {
      const auto defaults = profile->global_path.empty()
          ? default_connection_directory().parent_path() / "global.ini" : profile->global_path;
      if (open_wx_file_profile(profile->path, defaults, profile->draft.get(), profile->known_hosts_file,
                               [this] { update_top_window(); })) return true;
    }
    auto group = create_frame(profile != nullptr);
    group->frame->SetClientSize(group->frame->FromDIP(wxSize(800, 500)));
    SetTopWindow(group->frame);
    return add_tab(group, source, profile ? profile->path : path);
  }

  static std::filesystem::path path_argument(const wxString &argument) {
    // Windows paths must not pass through the ANSI code page.
    const auto name = argument.utf8_string();
    return std::filesystem::path(std::u8string(name.begin(), name.end()));
  }

public:
#ifdef __WXGTK__
  int OnExit() override {
    if (dock_dispatcher) shutdown_terminal_dock_bus();
    dock_dispatcher.reset();
    return wxApp::OnExit();
  }

  static inline auto launch_action = WxLauncherAction::show;
#endif

  bool OnInit() override {
#ifdef __WXGTK__
    // Follow the language and catalog location chosen by initialize_localization().
    // The wx catalog also serves file windows and dialogs that use _().
    wxFileTranslationsLoader::AddCatalogLookupPathPrefix(
        wxString::FromUTF8(bindtextdomain("elder-terms", nullptr)));
    auto *messages = new wxTranslations();
    wxTranslations::Set(messages);
    const auto available = messages->GetAvailableTranslations("elder-terms");
    for (const auto *language = g_get_language_names(); *language; ++language) {
      const auto code = wxString::FromUTF8(*language);
      if (code == "C" || code == "en") break;
      if (available.Index(code) == wxNOT_FOUND) continue;
      messages->SetLanguage(code);
      messages->AddCatalog("elder-terms");
      break;
    }
#endif
    if ((argc == 2 || argc == 3) && argv[1] == "--launcher") {
      launcher = create_profile_launcher(argc == 3 ? path_argument(argv[2]) : std::filesystem::path{},
          [this](const SettingsStore &settings, const auto &path) { return open_terminal(settings, path); },
          [this](const RemoteConnectionProfile &profile) { return open_terminal(profile); });
      SetTopWindow(launcher);
#ifdef __WXGTK__
      try {
        launcher_control = create_wx_launcher_control(*launcher, argc == 3 ? path_argument(argv[2])
            : default_connection_directory().parent_path());
      } catch (const std::exception &error) {
        std::fprintf(stderr, "Cannot start launcher: %s\n", error.what());
        launcher->Destroy();
        return false;
      }
      if (launch_action == WxLauncherAction::settings || launch_action == WxLauncherAction::about)
        wxQueueEvent(launcher, new wxCommandEvent(wxEVT_MENU,
            launch_action == WxLauncherAction::settings ? wxID_PREFERENCES : wxID_ABOUT));
#endif
      launcher->Bind(wxEVT_DESTROY, [this](wxWindowDestroyEvent &event) {
        if (event.GetEventObject() == launcher) {
#ifdef __WXGTK__
          launcher_control.reset();
#endif
          launcher = nullptr;
        }
        event.Skip();
      });
      return true;
    }
#ifdef __WXGTK__
    // Resolve the same defaults, theme, saved profile and read-only startup
    // layer for both terminal and file-service connections.
    std::vector<std::string> arguments;
    for (int i = 0; i < argc; ++i) arguments.push_back(wxString(argv[i]).utf8_string());
    std::vector<char *> raw;
    for (auto &argument : arguments) raw.push_back(argument.data());
    raw.push_back(nullptr);
    int remaining = argc;
    auto options = parse_launch_options(&remaining, raw.data());
    if (!select_new_window_connection(&options)) return false;
    if (remaining != 1 || (argc > 1 && !options.new_window && !options.config_path && !options.startup_config_path)) {
      std::fputs("Usage: wx-terminal [--new-window] [-c CONNECTION.ini] [-s STARTUP.ini] | --launcher [CONFIG_DIR] [--application-settings|--about|--autostart]\n", stderr);
      return false;
    }
    const auto global = default_global_config_path();
    auto profile = load_settings({.config_path = options.config_path,
                                  .startup_config_path = options.startup_config_path,
                                  .global_config_path = global}, 12.0);
    for (const auto &warning : profile.warnings) std::fprintf(stderr, "%s\n", warning.c_str());
    if (!profile.loaded || (options.new_window && !terminal_connection_profile(profile.store))) return false;
    const auto path = options.config_path.value_or(std::filesystem::path{});
    if (general_connection_kind(profile.store) == ConnectionKind::local_shell) {
      if (!options.test.ssh_known_hosts_file.empty()) return false;
      return open_terminal(profile.store, path);
    }
    return open_terminal(RemoteConnectionProfile{path, options.test.ssh_known_hosts_file, global,
        std::make_shared<const SettingsStore>(std::move(profile.store))});
#else
    const auto defaults = create_settings_store(local_shell_connection_setting_definitions());
    if (argc == 1) return open_terminal(defaults);
    if ((argc == 3 || argc == 4) && argv[1] == "-c") {
      const auto path = path_argument(argv[2]);
      auto loaded = load_local_shell_settings(path, defaults);
      if (loaded.status == LocalShellSettingsLoadStatus::connection_kind_mismatch) {
        wxString known_hosts;
        if (argc == 4 && (!argv[3].StartsWith("--test-ssh-known-hosts-file=", &known_hosts) ||
                          known_hosts.empty())) return false;
        return open_terminal(RemoteConnectionProfile{path, known_hosts.utf8_string()});
      }
      if (loaded.status != LocalShellSettingsLoadStatus::loaded) {
        std::fprintf(stderr, "Cannot open local connection: %s\n", loaded.error.c_str());
        return false;
      }
      if (argc == 3) return open_terminal(std::move(loaded.store));
    }
    std::fputs("Usage: wx-terminal [-c CONNECTION.ini | --launcher [CONFIG_DIR]]\n", stderr);
    return false;
#endif
  }
};

}

#ifdef __WXGTK__
wxIMPLEMENT_APP_NO_MAIN(elder_terms::TerminalApp);

int main(int argc, char **argv) {
  if (argc >= 2 && std::string_view(argv[1]) == "--launcher") {
    using elder_terms::WxLauncherAction;
    auto &action = elder_terms::TerminalApp::launch_action;
    const std::string_view last(argv[argc - 1]);
    if (last == "--application-settings") action = WxLauncherAction::settings;
    else if (last == "--about") action = WxLauncherAction::about;
    else if (last == "--autostart") action = WxLauncherAction::autostart;
    if (action != WxLauncherAction::show) argv[--argc] = nullptr;
    if (argc > 3) return 1;
    if (auto status = elder_terms::forward_wx_launcher_request(action)) return *status;
  }
  const auto root = argc == 3 && std::string_view(argv[1]) == "--launcher"
      ? std::filesystem::path(argv[2]) : elder_terms::default_connection_directory().parent_path();
  const auto language = elder_terms::load_application_ui_language_preference(root / "global.ini");
  const auto result = elder_terms::initialize_localization(language);
  for (const auto &warning : result.warnings) std::fprintf(stderr, "%s\n", warning.c_str());
  gtk_disable_setlocale();
  return wxEntry(argc, argv);
}
#else
wxIMPLEMENT_APP(elder_terms::TerminalApp);
#endif
