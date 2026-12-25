// elder-terms: A terminal application, inspired by personal computing in the 1990s.
// Copyright (c) Kouji Matsui. (@kekyo@mi.kekyo.net)
// Under MIT.
// https://github.com/kekyo/elder-terms/

#pragma once

#include <string>
#include <vector>

#include <elder-terms/settings/settings-store.h>

namespace elder_terms {

enum class SettingsUiText {
  general_tab,
  local_tab,
  telnet_tab,
  serial_tab,
  ssh_tab,
  sftp_tab,
  ftp_tab,
  terminal_tab,
  terminal_appearance_tab,
  macro_tab,
  links_tab,
  transfer_tab,
  logging_tab,
  apply,
  save,
  cancel,
  reset,
  select_file,
  open,
  select_terminal_font,
  font_add,
  font_remove,
  font_move_up,
  font_move_down,
  enabled,
  disabled,
  font_inherit_global,
  font_inherit_builtin,
  font_app_defaults,
  font_use_app_defaults,
  font_specify_connection,
  font_specify,
  no_color,
  default_color,
  custom_color,
  press_key_combination,
  clear_key_binding,
  use_global_default,
  use_built_in_default,
  macro_rules,
  macro_id,
  macro_regex,
  macro_action,
  macro_send,
  macro_command,
  macro_arguments,
  macro_add,
  macro_remove,
  macro_move_up,
  macro_move_down,
  macro_send_action,
  macro_command_action,
  macro_add_argument,
  macro_remove_argument,
  serial_no_device,
  serial_stable_id,
  serial_usb_serial,
  serial_current_node,
  unavailable,
  ip_scan,
  ip_address,
  resolved_name,
  ssh_sftp_port_column,
  telnet_port_column,
  ftp_port_column,
  ftps_port_column,
  webdav_https_port_column,
  webdav_http_port_column,
  smb_port_column,
  nfs_port_column,
  ip_scan_description,
  scanning,
  scan_complete,
  scan_failed,
};

const char *settings_ui_text(SettingsUiText text);

std::string setting_label(const SettingKey &key);

/** @param key Setting identity. @returns Values with a registered label in display order. */
std::vector<std::string> labeled_setting_choices(const SettingKey &key);

std::string setting_choice_label(const SettingKey &key,
                                 const std::string &value);

std::string inherited_setting_label(const std::string &value,
                                    SettingValueSource source);
/** Formats an inherited value with its global/built-in source or named theme. */
std::string setting_fallback_label(const SettingsStore &store, const SettingKey &key,
                                   const std::string &value);

std::string settings_validation_message(const std::string &reason);

} // namespace elder_terms
