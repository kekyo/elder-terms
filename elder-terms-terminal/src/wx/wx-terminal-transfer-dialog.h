// elder-terms: A terminal application, inspired by personal computing in the 1990s.
// Copyright (c) Kouji Matsui. (@kekyo@mi.kekyo.net)
// Under MIT.
// https://github.com/kekyo/elder-terms/

#pragma once

#include "../terminal-transfer.h"
#include <cstddef>
#include <optional>
#include <string>
#include <vector>

class wxWindow;

namespace elder_terms {

struct TerminalHost;

/** One user-visible modem mode, including its wire options. */
struct WxTerminalTransferMode {
  /** Protocol selected by the user. */
  TerminalTransferProtocol protocol;
  /** Direction selected by the user. */
  TerminalTransferDirection direction;
  /** Protocol-specific packet, checksum, or streaming option. */
  TerminalTransferOptions options;
};

/**
 * Returns the mode at the transfer dialog's selected row.
 * @param index Zero-based selected row.
 * @return Mode, or no value when the selection is invalid.
 */
std::optional<WxTerminalTransferMode> wx_terminal_transfer_mode(std::size_t index);

/**
 * Selects a local text file and sends it through the live terminal.
 * @param parent Window owning the file chooser.
 * @param host Connected terminal with a text send callback.
 */
void choose_wx_terminal_text_file(wxWindow &parent, TerminalHost &host);

/**
 * Opens the modem transfer dialog with a file or directory chooser.
 * @param parent Window owning the dialog.
 * @param host Connected terminal with modem callbacks.
 * @param mode Selected transfer mode for a direct command, or empty for manual setup.
 */
void show_wx_modem_transfer_dialog(wxWindow &parent, TerminalHost &host,
                                   std::optional<std::size_t> mode = std::nullopt);

/**
 * Offers supported send methods for files dropped on the terminal.
 * @param parent Window used to present the menu.
 * @param host Connected terminal receiving the files.
 * @param local_shell Whether the session is a local shell.
 * @param files Local regular file paths supplied by the drop target.
 */
void show_wx_terminal_file_drop_menu(wxWindow &parent, TerminalHost &host,
                                     bool local_shell, const std::vector<std::string> &files);

}
