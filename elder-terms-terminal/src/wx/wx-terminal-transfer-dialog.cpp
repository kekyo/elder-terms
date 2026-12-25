// elder-terms: A terminal application, inspired by personal computing in the 1990s.
// Copyright (c) Kouji Matsui. (@kekyo@mi.kekyo.net)
// Under MIT.
// https://github.com/kekyo/elder-terms/

#include "wx-terminal-transfer-dialog.h"
#include "terminal-host.h"

#include <elder-terms/settings/transfer-settings.h>
#include <filesystem>
#include <wx/button.h>
#include <wx/choice.h>
#include <wx/dialog.h>
#include <wx/dirdlg.h>
#include <wx/filedlg.h>
#include <wx/gauge.h>
#include <wx/menu.h>
#include <wx/msgdlg.h>
#include <wx/sizer.h>
#include <wx/stattext.h>
#include <wx/textctrl.h>
#include <wx/window.h>

namespace elder_terms {

std::optional<WxTerminalTransferMode> wx_terminal_transfer_mode(std::size_t index) {
  WxTerminalTransferMode mode{};
  switch (index) {
    case 0:
      mode.protocol = TerminalTransferProtocol::xmodem;
      mode.options.xmodem_packet_size = TerminalTransferXmodemPacketSize::bytes_128;
      break;
    case 1: mode.protocol = TerminalTransferProtocol::ymodem; break;
    case 2: mode.protocol = TerminalTransferProtocol::zmodem; break;
    case 3:
      mode.protocol = TerminalTransferProtocol::xmodem;
      mode.direction = TerminalTransferDirection::receive;
      mode.options.xmodem_checksum_mode = TerminalTransferXmodemChecksumMode::checksum;
      break;
    case 4:
      mode.protocol = TerminalTransferProtocol::ymodem;
      mode.direction = TerminalTransferDirection::receive;
      mode.options.ymodem_variant = TerminalTransferYmodemVariant::standard;
      break;
    case 5:
      mode.protocol = TerminalTransferProtocol::zmodem;
      mode.direction = TerminalTransferDirection::receive;
      break;
    case 6:
      mode.protocol = TerminalTransferProtocol::xmodem;
      mode.direction = TerminalTransferDirection::receive;
      mode.options.xmodem_checksum_mode = TerminalTransferXmodemChecksumMode::crc;
      break;
    case 7:
      mode.protocol = TerminalTransferProtocol::xmodem;
      mode.options.xmodem_packet_size = TerminalTransferXmodemPacketSize::bytes_1024;
      break;
    case 8:
      mode.protocol = TerminalTransferProtocol::ymodem;
      mode.direction = TerminalTransferDirection::receive;
      mode.options.ymodem_variant = TerminalTransferYmodemVariant::g;
      break;
    default: return std::nullopt;
  }
  return mode;
}

void choose_wx_terminal_text_file(wxWindow &parent, TerminalHost &host) {
  if (!host.send_text_file) return;
  const auto send = host.send_text_file;
  const auto lifetime = host.lifetime;
  const auto folder = wxString::FromUTF8(transfer_base_path(host.settings));
  wxFileDialog chooser(nullptr, _("Select text file"), folder, wxEmptyString,
                       wxFileSelectorDefaultWildcardStr, wxFD_OPEN | wxFD_FILE_MUST_EXIST);
  if (chooser.ShowModal() == wxID_OK && !lifetime.expired() && !send(chooser.GetPath().utf8_string()))
    wxMessageBox(_("Text send unavailable"), _("Text (Send)"), wxOK | wxICON_WARNING, &parent);
}

static void modem_transfer_dialog(TerminalHost &host, std::optional<std::size_t> initial_mode,
                                  std::vector<std::string> selected_files) {
  if (!host.start_modem || (initial_mode && !wx_terminal_transfer_mode(*initial_mode))) return;
  const auto start_modem = host.start_modem;
  const auto cancel_modem = host.cancel_modem;
  const auto lifetime = host.lifetime;
  const auto folder = wxString::FromUTF8(transfer_base_path(host.settings));
  // A disconnected frame can disappear while a nested file chooser is open.
  wxDialog dialog(nullptr, wxID_ANY, _("Modem transfer"), wxDefaultPosition, wxDefaultSize,
                  wxDEFAULT_DIALOG_STYLE | wxDIALOG_NO_PARENT | wxRESIZE_BORDER);
  auto *content = new wxBoxSizer(wxVERTICAL);
  const auto gap = dialog.FromDIP(8);
  content->Add(new wxStaticText(&dialog, wxID_ANY,
      _("Send a file or receive into a directory. XMODEM receives as received.bin.")), 0, wxALL, gap);
  auto *path = new wxTextCtrl(&dialog, wxID_ANY);
  content->Add(path, 0, wxEXPAND | wxLEFT | wxRIGHT | wxBOTTOM, gap);
  auto *protocol = new wxChoice(&dialog, wxID_ANY);
  for (const auto &label : {_("Send XMODEM"), _("Send YMODEM"), _("Send ZMODEM"),
                            _("Receive XMODEM"), _("Receive YMODEM"), _("Receive ZMODEM"),
                            _("Receive XMODEM CRC"), _("Send XMODEM 1K"), _("Receive YMODEM-g")})
    protocol->Append(label);
  protocol->SetSelection(static_cast<int>(initial_mode.value_or(0)));
  content->Add(protocol, 0, wxEXPAND | wxLEFT | wxRIGHT, gap);
  auto *browse = new wxButton(&dialog, wxID_ANY, _("Browse..."));
  content->Add(browse, 0, wxALIGN_RIGHT | wxLEFT | wxRIGHT | wxTOP, gap);
  auto *message = new wxStaticText(&dialog, wxID_ANY, _("Choose a file or directory."),
                                   wxDefaultPosition, wxDefaultSize, wxST_NO_AUTORESIZE | wxST_ELLIPSIZE_END);
  content->Add(message, 0, wxEXPAND | wxALL, gap);
  auto *progress = new wxGauge(&dialog, wxID_ANY, 100);
  content->Add(progress, 0, wxEXPAND | wxLEFT | wxRIGHT | wxBOTTOM, gap);
  progress->Hide();
  auto *buttons = new wxBoxSizer(wxHORIZONTAL);
  auto *start = new wxButton(&dialog, wxID_ANY, _("&Transfer"));
  auto *cancel = new wxButton(&dialog, wxID_CANCEL);
  buttons->Add(start, 0, wxRIGHT, gap);
  buttons->Add(cancel);
  content->Add(buttons, 0, wxALIGN_RIGHT | wxLEFT | wxRIGHT | wxBOTTOM, gap);
  dialog.SetSizerAndFit(content);
  start->SetDefault();
  path->SetFocus();
  bool running = false;
  bool canceled = false;
  path->Bind(wxEVT_TEXT, [&](wxCommandEvent &) { selected_files.clear(); });
  const auto select_path = [&] {
    const auto mode = wx_terminal_transfer_mode(protocol->GetSelection());
    if (!mode) return;
    if (mode->direction == TerminalTransferDirection::receive) {
      wxDirDialog chooser(nullptr, _("Select receive directory"), folder);
      if (chooser.ShowModal() != wxID_OK) return;
      path->ChangeValue(chooser.GetPath());
      selected_files.clear();
    } else {
      const bool multiple = mode->protocol != TerminalTransferProtocol::xmodem;
      wxFileDialog chooser(nullptr, _("Select files to send"), folder, wxEmptyString,
                           wxFileSelectorDefaultWildcardStr,
                           wxFD_OPEN | wxFD_FILE_MUST_EXIST | (multiple ? wxFD_MULTIPLE : 0));
      if (chooser.ShowModal() != wxID_OK) return;
      wxArrayString files;
      chooser.GetPaths(files);
      selected_files.clear();
      for (const auto &file : files) selected_files.push_back(file.utf8_string());
      if (!selected_files.empty()) path->ChangeValue(wxString::FromUTF8(selected_files.front()));
    }
  };
  browse->Bind(wxEVT_BUTTON, [&](wxCommandEvent &) { select_path(); });
  auto stop = [&] {
    if (!running) dialog.EndModal(wxID_CANCEL);
    else if (cancel_modem && !canceled && !lifetime.expired()) {
      canceled = true;
      cancel->Disable();
      cancel_modem();
    }
  };
  cancel->Bind(wxEVT_BUTTON, [&](wxCommandEvent &) { stop(); });
  dialog.Bind(wxEVT_CLOSE_WINDOW, [&](wxCloseEvent &) { stop(); });
  const auto begin_transfer = [&] {
    if (running || lifetime.expired()) return;
    const auto mode = wx_terminal_transfer_mode(protocol->GetSelection());
    if (!mode) return;
    const auto name = path->GetValue().utf8_string();
    if (name.empty() || !std::filesystem::path(name).is_absolute()) {
      message->SetLabel(_("An absolute file or directory path is required."));
      path->SetFocus();
      return;
    }
    TerminalTransferRequest request;
    request.protocol = mode->protocol;
    request.direction = mode->direction;
    request.options = mode->options;
    if (mode->direction == TerminalTransferDirection::send)
      request.source_file_uris = selected_files.empty() ? std::vector<std::string>{name} : selected_files;
    else request.base_path = name;
    request.status = [message](const std::string &text) { message->SetLabel(wxString::FromUTF8(text)); };
    request.progress = [progress](TerminalTransferProgress state) {
      if (state.fraction) progress->SetValue(static_cast<int>(*state.fraction * 100));
      else progress->Pulse();
    };
    request.finished = [&](bool succeeded) {
      if (succeeded) progress->SetValue(100);
      running = false;
      dialog.SetTitle(succeeded ? _("Transfer complete") :
                      canceled ? _("Transfer canceled") : _("Transfer failed"));
      cancel->SetLabel(_("&Close"));
      cancel->Enable();
      cancel->SetFocus();
    };
    running = true;
    progress->Show();
    dialog.Fit();
    dialog.SetTitle(_("Transferring"));
    message->SetLabel(_("Waiting for the peer"));
    path->Disable();
    protocol->Disable();
    browse->Disable();
    start->Disable();
    cancel->SetFocus();
    if (!start_modem(std::move(request))) {
      running = false;
      dialog.SetTitle(_("Transfer failed"));
      message->SetLabel(_("The connection is unavailable or busy."));
    }
  };
  start->Bind(wxEVT_BUTTON, [&](wxCommandEvent &) { begin_transfer(); });
  if (initial_mode) {
    if (selected_files.empty()) select_path();
    else path->ChangeValue(wxString::FromUTF8(selected_files.front()));
    if (lifetime.expired() || path->IsEmpty()) return;
    dialog.CallAfter(begin_transfer);
  }
  dialog.ShowModal();
  if (!lifetime.expired() && host.connected) host.focus();
}

void show_wx_modem_transfer_dialog(TerminalHost &host,
                                   std::optional<std::size_t> initial_mode) {
  modem_transfer_dialog(host, initial_mode, {});
}

void show_wx_terminal_file_drop_menu(wxWindow &parent, TerminalHost &host,
                                     bool local_shell, const std::vector<std::string> &files) {
  if (files.empty() || (local_shell && files.size() != 1)) return;
  for (const auto &file : files) {
    std::error_code error;
    if (!std::filesystem::is_regular_file(file, error)) return;
  }
  wxMenu menu;
  constexpr int first_mode = wxID_HIGHEST + 1;
  if (files.size() == 1 && host.send_text_file) menu.Append(wxID_OPEN, _("Text (Send)"));
  if (!local_shell && host.start_modem) {
    if (files.size() == 1) {
      menu.Append(first_mode, _("XMODEM (send)"));
      menu.Append(first_mode + 7, _("XMODEM 1K (send)"));
    }
    menu.Append(first_mode + 1, _("YMODEM (send)"));
    menu.Append(first_mode + 2, _("ZMODEM (send)"));
  }
  const auto lifetime = host.lifetime;
  const auto choice = parent.GetPopupMenuSelectionFromUser(menu);
  if (choice == wxID_NONE || lifetime.expired()) return;
  if (choice == wxID_OPEN) {
    host.send_text_file(files.front());
    return;
  }
  if (choice >= first_mode) modem_transfer_dialog(host, choice - first_mode, files);
}

}
