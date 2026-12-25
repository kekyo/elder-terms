// elder-terms: A terminal application, inspired by personal computing in the 1990s.
// Copyright (c) Kouji Matsui. (@kekyo@mi.kekyo.net)
// Under MIT.
// https://github.com/kekyo/elder-terms/

#include "wx-address-chooser.h"
#include "../../elder-terms-terminal/src/wx/terminal-dispatcher.h"
#include "../../shared/src/settings-widget/settings-presentation.h"
#include <algorithm>
#include <wx/button.h>
#include <wx/gauge.h>
#include <wx/listctrl.h>
#include <wx/sizer.h>
#include <wx/stattext.h>
#include <wx/textctrl.h>
#include <wx/weakref.h>

namespace elder_terms {

static wxString label(SettingsUiText id) {
  return wxString::FromUTF8(settings_ui_text(id));
}

WxAddressChooser::WxAddressChooser(wxWindow &parent)
    : wxDialog(&parent, wxID_ANY, label(SettingsUiText::ip_scan), wxDefaultPosition,
               wxDefaultSize, wxDEFAULT_DIALOG_STYLE | wxRESIZE_BORDER) {
  const auto gap = FromDIP(8);
  auto *content = new wxBoxSizer(wxVERTICAL);
  content->Add(new wxStaticText(this, wxID_ANY, label(SettingsUiText::ip_scan_description)),
               0, wxALL, gap);
  list = new wxListCtrl(this, wxID_ANY, wxDefaultPosition, wxDefaultSize,
                        wxLC_REPORT | wxLC_SINGLE_SEL | wxLC_HRULES);
  list->SetName("discovered-hosts");
  list->AppendColumn(label(SettingsUiText::ip_address), wxLIST_FORMAT_LEFT, FromDIP(145));
  list->AppendColumn(label(SettingsUiText::resolved_name), wxLIST_FORMAT_LEFT, FromDIP(220));
  for (const auto title : {SettingsUiText::ssh_sftp_port_column, SettingsUiText::telnet_port_column,
           SettingsUiText::ftp_port_column, SettingsUiText::ftps_port_column,
           SettingsUiText::webdav_https_port_column, SettingsUiText::webdav_http_port_column,
           SettingsUiText::smb_port_column, SettingsUiText::nfs_port_column}) {
    const auto text = label(title);
    list->AppendColumn(text, wxLIST_FORMAT_CENTRE, list->GetTextExtent(text).GetWidth() + 3 * gap);
  }
  list->Bind(wxEVT_LIST_ITEM_ACTIVATED, [this](wxListEvent &event) {
    const auto index = event.GetIndex();
    if (index < 0 || index >= list->GetItemCount()) return;
    choice = list->GetItemText(index, 1);
    if (choice.empty()) choice = list->GetItemText(index);
    EndModal(wxID_OK);
  });
  content->Add(list, 1, wxEXPAND | wxLEFT | wxRIGHT, gap);
  auto *footer = new wxBoxSizer(wxHORIZONTAL);
  state = new wxStaticText(this, wxID_ANY, label(SettingsUiText::scanning));
  progress = new wxGauge(this, wxID_ANY, 100);
  progress->SetName("address-progress");
  footer->Add(state, 0, wxALIGN_CENTER_VERTICAL);
  footer->Add(progress, 1, wxLEFT | wxRIGHT | wxALIGN_CENTER_VERTICAL, gap);
  footer->Add(new wxButton(this, wxID_CANCEL, label(SettingsUiText::cancel)), 0, wxALIGN_CENTER_VERTICAL);
  content->Add(footer, 0, wxEXPAND | wxALL, gap);
  SetSizer(content);
  SetClientSize(FromDIP(wxSize(1000, 360)));
}

IpScannerCallbacks WxAddressChooser::callbacks() {
  const auto view = wxWeakRef<WxAddressChooser>(this);
  return {
      .entry_changed = [view](const IpScanEntry &entry) {
        if (!view) return;
        auto &list = *view->list;
        const auto address = wxString::FromUTF8(entry.address);
        auto row = list.FindItem(-1, address);
        if (row == wxNOT_FOUND) row = list.InsertItem(list.GetItemCount(), address);
        list.SetItem(row, 1, wxString::FromUTF8(entry.resolved_name));
        int column = 2;
        for (const auto port : {22, 23, 21, 990, 443, 80, 445, 2049})
          list.SetItem(row, column++, std::ranges::find(entry.open_ports, port) == entry.open_ports.end()
              ? wxString() : wxString::FromUTF8("✓"));
      },
      .progress_changed = [view](const IpScanProgress &value) {
        if (!view) return;
        view->progress->SetValue(value.total_addresses == 0 ? 0 :
            static_cast<int>(100 * value.completed_addresses / value.total_addresses));
      },
      .completed = [view] {
        if (!view) return;
        view->progress->SetValue(100);
        view->state->SetLabelText(label(SettingsUiText::scan_complete));
        view->Layout();
      }};
}

void WxAddressChooser::failed(const std::string &reason) {
  state->SetLabelText(label(SettingsUiText::scan_failed) + " — " + wxString::FromUTF8(reason));
  Layout();
}

static cardio::promise<void> load_candidates(wxWeakRef<WxAddressChooser> dialog,
                                             cardio::cancellation stop) {
  try {
    co_await scan_ipv4_hosts_async(create_system_ip_scanner_dependencies(), dialog->callbacks(), stop);
  } catch (const cardio::canceled_exception &) {
  } catch (const std::exception &error) {
    if (dialog) dialog->failed(error.what());
  }
}

void choose_wx_address(wxTextCtrl &address) {
  auto dispatcher = terminal_dispatcher();
  cardio::cancellation_source stop;
  WxAddressChooser dialog(address);
  auto task = load_candidates(&dialog, stop.get_cancellation());
  const auto result = dialog.ShowModal();
  stop.cancel();
  if (result == wxID_OK) address.SetValue(dialog.selected_address());
}

}
