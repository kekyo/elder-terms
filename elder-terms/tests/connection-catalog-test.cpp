// elder-terms: A terminal application, inspired by personal computing in the 1990s.
// Copyright (c) Kouji Matsui. (@kekyo@mi.kekyo.net)
// Under MIT.
// https://github.com/kekyo/elder-terms/

#include "connection-catalog.h"
#include <elder-terms/settings/ftp-settings.h>
#include <elder-terms/settings/http-settings.h>
#include <elder-terms/settings/webdav-settings.h>
#include <elder-terms/settings/smb-settings.h>
#include <elder-terms/settings/nfs-settings.h>

#include <elder-terms/settings/local-session-settings.h>
#include <elder-terms/settings/ssh-settings.h>
#include <elder-terms/settings/serial-settings.h>
#include <elder-terms/settings/terminal-settings.h>

#include <chrono>
#include <algorithm>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <memory>
#include <stdexcept>
#include <string>
#include <vector>

#include <glib.h>

static void expect(bool condition, const char *message) {
  if (!condition) throw std::runtime_error(message);
}

static std::filesystem::path temporary_directory() {
  const auto id = std::chrono::steady_clock::now().time_since_epoch().count();
  const auto path = std::filesystem::temp_directory_path() /
                    ("elder-terms-catalog-" + std::to_string(id));
  std::filesystem::create_directories(path);
  return path;
}

static void write_file(const std::filesystem::path &path,
                       const std::string &contents) {
  std::ofstream stream(path);
  stream << contents;
  expect(stream.good(), "test fixture should be written");
}

static std::string read_file(const std::filesystem::path &path) {
  std::ifstream stream(path);
  return std::string(std::istreambuf_iterator<char>(stream), {});
}

static void test_save_local_preserves_unedited_values() {
  const auto directory = temporary_directory();
  const auto original = directory / "Original.ini";
  write_file(original, "# Keep this comment\n[general]\ntype=local\nconnection_id=abc\n"
                       "[local]\ncommand_line=old-shell\nterminal_type=xterm\n"
                       "custom_local=keep\n[terminal]\nwidth=91\n");
  auto store = elder_terms::create_settings_store(
      elder_terms::local_shell_connection_setting_definitions());
  expect(elder_terms::set_explicit_setting_value(
             &store, elder_terms::local_command_line_setting_key(),
             std::string("new-shell")),
         "local command should be accepted");
  const auto saved = elder_terms::save_local_connection_profile(
      directory, original, "Original", store);
  expect(saved.saved && saved.path == original,
         "local profile should save under its existing name");
  const auto contents = read_file(saved.path);
  expect(contents.find("command_line=new-shell") != std::string::npos,
         "edited local command should be saved");
  expect(contents.find("terminal_type=xterm") != std::string::npos &&
             contents.find("custom_local=keep") != std::string::npos &&
             contents.find("width=91") != std::string::npos &&
             contents.find("connection_id=abc") != std::string::npos &&
             contents.find("# Keep this comment") != std::string::npos,
         "other groups and unedited keys should remain");
  expect(contents.find("name=") == std::string::npos,
         "existing general settings should not gain a name");
  expect(!elder_terms::save_local_connection_profile(
              directory, original, "Renamed", store).saved,
         "saving an existing profile should not rename it");
  std::filesystem::remove_all(directory);
}

static void test_rejects_collision_traversal_and_nonlocal() {
  const auto directory = temporary_directory();
#ifndef _WIN32
  const auto local_store = elder_terms::create_settings_store(
      elder_terms::local_shell_connection_setting_definitions());
  expect(elder_terms::save_local_connection_profile(
             directory, std::nullopt, "Work: Laptop.", local_store).saved,
         "Linux profile names may contain a colon and a trailing period");
#endif
  const auto local = directory / "Local.ini";
  const auto remote = directory / "Remote.ini";
  write_file(local, "[general]\ntype=local\n");
  write_file(remote, "[general]\ntype=ssh\n[ssh]\nhost=example.org\n");
  const auto store = elder_terms::create_settings_store(
      elder_terms::local_shell_connection_setting_definitions());
  expect(!elder_terms::save_local_connection_profile(
              directory, std::nullopt, "Local", store).saved,
         "duplicate name should be rejected");
  expect(!elder_terms::save_local_connection_profile(
              directory, std::nullopt, "..\\escape", store).saved,
         "Windows path separator should be rejected");
  expect(!elder_terms::save_local_connection_profile(
              directory, directory / ".." / "outside.ini", "New", store).saved,
         "original path traversal should be rejected");
  expect(!elder_terms::save_local_connection_profile(
              directory, remote, "Remote", store).saved,
         "non-local profile should be rejected");
  expect(read_file(remote).find("type=ssh") != std::string::npos,
         "rejected save should not change remote profile");
  std::filesystem::remove_all(directory);
}

static void test_saves_new_local_and_unicode_path() {
  const auto directory = temporary_directory() /
                         std::filesystem::path(u8"接続一覧");
  auto store = elder_terms::create_settings_store(
      elder_terms::local_shell_connection_setting_definitions());
  expect(elder_terms::set_explicit_setting_value(
             &store, elder_terms::local_terminal_type_setting_key(),
             std::string("xterm-256color")),
         "terminal type should be accepted");
  const auto saved = elder_terms::save_local_connection_profile(
      directory, std::nullopt, "日本語", store);
  expect(saved.saved && std::filesystem::exists(saved.path),
         "unicode profile path should be saved");
  const auto contents = read_file(saved.path);
  expect(contents.find("type=local") != std::string::npos &&
             contents.find("name=日本語") != std::string::npos &&
             contents.find("terminal_type=xterm-256color") != std::string::npos,
         "new profile should contain local type and explicit setting");
  const auto profiles = elder_terms::list_connection_profiles(directory);
  expect(profiles.size() == 1 && profiles.front().name == "日本語",
         "unicode profile name should round-trip through catalog listing");
  const auto updated = elder_terms::save_local_connection_profile(
      directory, saved.path, "日本語", store);
  expect(updated.saved && std::filesystem::exists(updated.path),
         "unicode profile path should save again");
  std::filesystem::remove_all(directory.parent_path());
}

static void test_new_profile_omits_inherited_values() {
  const auto directory = temporary_directory();
  const auto store = elder_terms::create_settings_store(
      elder_terms::local_shell_connection_setting_definitions());
  const auto saved = elder_terms::save_local_connection_profile(
      directory, std::nullopt, "Inherited", store);
  expect(saved.saved, "new inherited profile should save");
  const auto contents = read_file(saved.path);
  expect(contents.find("[local]") != std::string::npos,
         "new local profile should have a local group");
  expect(contents.find("command_line=") == std::string::npos &&
             contents.find("terminal_type=") == std::string::npos,
         "inherited local values should not become explicit");
  std::filesystem::remove_all(directory);
}

static void test_clear_local_override_restores_inheritance() {
  const auto directory = temporary_directory();
  const auto original = directory / "Local.ini";
  write_file(original, "[general]\ntype=local\n[local]\nterminal_type=vt100\n"
                       "custom_local=keep\n");
  auto store = elder_terms::create_settings_store(
      elder_terms::local_shell_connection_setting_definitions());
  const auto key = elder_terms::local_terminal_type_setting_key();
  expect(elder_terms::set_explicit_setting_value(&store, key,
                                                std::string("vt100")) &&
             elder_terms::clear_explicit_setting_value(&store, key),
         "local override should be clearable");
  const auto saved = elder_terms::save_local_connection_profile(
      directory, original, "Local", store);
  expect(saved.saved, "cleared local override should save");
  const auto contents = read_file(original);
  expect(contents.find("terminal_type=") == std::string::npos &&
             contents.find("custom_local=keep") != std::string::npos,
         "cleared override should inherit while other local keys remain");
  std::filesystem::remove_all(directory);
}

static void test_shared_connection_settings_are_saved_and_inherited() {
  const auto directory = temporary_directory();
  const auto original = directory / "Local.ini";
  write_file(original, "# Keep profile comment\n[general]\ntype=local\n"
                       "[local]\ncommand_line=/bin/sh\n[terminal]\nwidth=91\n"
                       "custom=keep\n");
  const elder_terms::SettingKey width{"terminal", "width"};
  auto store = elder_terms::create_settings_store({
      {elder_terms::local_command_line_setting_key(), std::string()},
      {width, gint64{80}},
  });
  expect(elder_terms::set_explicit_setting_value(&store, width, gint64{120}),
         "terminal width should be editable");
  auto saved = elder_terms::save_local_connection_profile(
      directory, original, "Local", store);
  expect(saved.saved, "shared terminal setting should save");
  auto contents = read_file(original);
  expect(contents.find("width=120") != std::string::npos &&
             contents.find("custom=keep") != std::string::npos &&
             contents.find("# Keep profile comment") != std::string::npos,
         "edited terminal width and unrelated data should remain");
  expect(elder_terms::clear_explicit_setting_value(&store, width),
         "terminal width should restore inheritance");
  saved = elder_terms::save_local_connection_profile(
      directory, original, "Local", store);
  contents = read_file(original);
  expect(saved.saved && contents.find("width=") == std::string::npos &&
             contents.find("custom=keep") != std::string::npos,
         "clearing terminal width should remove only its override");
  std::filesystem::remove_all(directory);
}

static void test_connection_macro_and_link_rules_are_saved() {
  const auto directory = temporary_directory();
  auto store = elder_terms::create_settings_store(
      elder_terms::local_shell_connection_setting_definitions());
  const elder_terms::MacroRule macro{
      .id = "reply", .pattern = "^hello$",
      .action = elder_terms::MacroSendAction{"world"}};
  const elder_terms::HyperlinkActionRule link{
      .id = "example", .recognition_source = elder_terms::HyperlinkRecognitionSource::terminal_text,
      .pattern = "^example$", .command = "xdg-open", .arguments = {"${0}"}};
  elder_terms::set_macro_rules(&store, {macro});
  elder_terms::set_hyperlink_actions(&store, true, {link});
  const auto saved = elder_terms::save_local_connection_profile(
      directory, std::nullopt, "Rules", store);
  expect(saved.saved, "connection rules should save");
  const auto contents = read_file(saved.path);
  expect(contents.find("[macro.reply]") != std::string::npos &&
             contents.find("send=world") != std::string::npos &&
             contents.find("[hyperlink.example]") != std::string::npos &&
             contents.find("command=xdg-open") != std::string::npos,
         "macro and hyperlink rules should be serialized");
  auto file = std::unique_ptr<GKeyFile, decltype(&g_key_file_unref)>(
      g_key_file_new(), g_key_file_unref);
  expect(g_key_file_load_from_file(file.get(), saved.path.string().c_str(),
                                   G_KEY_FILE_NONE, nullptr),
         "saved rule profile should load");
  auto restored = elder_terms::create_settings_store(
      elder_terms::local_shell_connection_setting_definitions());
  std::vector<std::string> warnings;
  elder_terms::load_connection_rules_from_key_file(&restored, file.get(), &warnings);
  expect(warnings.empty() && restored.macro_rules == std::vector{macro} &&
             restored.hyperlink_rules == std::vector{link},
         "rules should round-trip without losing details");
  write_file(saved.path, "# Retain rule comment\n[general]\ntype=local\n"
                         "[local]\n[macro.reply]\nregex=^hello$\nsend=world\n"
                         "custom_macro=keep\n[hyperlink]\nenabled=true\n"
                         "[hyperlink.example]\nsource=terminal-text\nregex=^example$\n"
                         "command=xdg-open\narguments=${0};\nwhole_token=false\n"
                         "custom_link=keep\n");
  auto amended = restored;
  elder_terms::set_macro_rules(&amended, {macro, {
      .id = "second", .pattern = "^second$",
      .action = elder_terms::MacroSendAction{"done"}}});
  elder_terms::set_hyperlink_actions(&amended, true, {link, {
      .id = "second", .recognition_source = elder_terms::HyperlinkRecognitionSource::terminal_text,
      .pattern = "^second$", .command = "xdg-open", .arguments = {"${0}"}}});
  const auto updated = elder_terms::save_local_connection_profile(
      directory, saved.path, "Rules", amended);
  const auto updated_contents = read_file(saved.path);
  expect(updated.saved &&
             updated_contents.find("custom_macro=keep") != std::string::npos &&
             updated_contents.find("custom_link=keep") != std::string::npos &&
             updated_contents.find("# Retain rule comment") != std::string::npos &&
             updated_contents.find("[macro.second]") != std::string::npos &&
             updated_contents.find("[hyperlink.second]") != std::string::npos,
         "adding rules should preserve untouched rule groups");
  std::filesystem::remove_all(directory);
}

static void test_global_settings_keep_unknown_keys() {
  const auto directory = temporary_directory();
  const auto path = directory / "global.ini";
  write_file(path, "# Keep global comment\n[terminal]\nwidth=91\ncustom=keep\n");
  auto store = elder_terms::create_settings_store(
      elder_terms::terminal_setting_definitions(
          elder_terms::default_terminal_display_settings(14)));
  expect(elder_terms::set_explicit_setting_value(
             &store, elder_terms::make_setting_key("terminal", "width"),
             static_cast<gint64>(120)), "width draft should be valid");
  const auto saved = elder_terms::save_global_settings_profile(path, store);
  const auto contents = read_file(path);
  expect(saved.saved && contents.find("width=120") != std::string::npos &&
             contents.find("custom=keep") != std::string::npos &&
             contents.find("# Keep global comment") != std::string::npos,
         "global edit should preserve unrelated keys and comments");
  std::filesystem::remove_all(directory);
}

static void test_duplicate_rule_identifiers_do_not_write_profiles() {
  const auto directory = temporary_directory();
  auto macros = elder_terms::create_settings_store(
      elder_terms::local_shell_connection_setting_definitions());
  elder_terms::set_macro_rules(&macros, {
      {.id = "same", .pattern = "^one$", .action = elder_terms::MacroSendAction{"one"}},
      {.id = "same", .pattern = "^two$", .action = elder_terms::MacroSendAction{"two"}}});
  const auto macro_result = elder_terms::save_local_connection_profile(
      directory, std::nullopt, "Duplicate macros", macros);
  expect(!macro_result.saved &&
             !std::filesystem::exists(directory / "Duplicate macros.ini"),
         "duplicate macro identifiers must not overwrite another rule");

  const auto original = directory / "Existing.ini";
  write_file(original, "[general]\ntype=local\n[local]\ncommand_line=/bin/sh\n");
  const auto original_contents = read_file(original);
  auto links = elder_terms::create_settings_store(
      elder_terms::local_shell_connection_setting_definitions());
  elder_terms::HyperlinkActionRule link;
  link.id = "same";
  link.pattern = "^one$";
  link.command = "xdg-open";
  elder_terms::set_hyperlink_actions(&links, true, {link, link});
  const auto link_result = elder_terms::save_local_connection_profile(
      directory, original, "Existing", links);
  expect(!link_result.saved && read_file(original) == original_contents,
         "duplicate hyperlink identifiers must leave existing file unchanged");
  std::filesystem::remove_all(directory);
}

static void test_rule_priority_order_survives_save_and_reload() {
  const auto directory = temporary_directory();
  const auto path = directory / "Ordered.ini";
  write_file(path, "# Profile comment\n[general]\ntype=local\n[local]\n"
                   "[macro.first]\nregex=^first$\nsend=one\ncustom_first=keep\n"
                   "# Second rule comment\n[macro.second]\nregex=^second$\nsend=two\n"
                   "[hyperlink]\nenabled=true\n"
                   "[hyperlink.first]\nsource=osc8\nregex=^first$\ncommand=one\n"
                   "custom_link=keep\n"
                   "[hyperlink.second]\nsource=osc8\nregex=^second$\ncommand=two\n");
  auto file = std::unique_ptr<GKeyFile, decltype(&g_key_file_unref)>(
      g_key_file_new(), g_key_file_unref);
  expect(g_key_file_load_from_file(file.get(), path.string().c_str(),
                                   G_KEY_FILE_NONE, nullptr), "priority fixture loads");
  auto store = elder_terms::create_settings_store(
      elder_terms::local_shell_connection_setting_definitions());
  std::vector<std::string> warnings;
  elder_terms::load_connection_rules_from_key_file(&store, file.get(), &warnings);
  expect(warnings.empty() && store.macro_rules.size() == 2 &&
             store.hyperlink_rules.size() == 2, "priority fixture parses");
  auto macro_rules = store.macro_rules;
  auto link_rules = store.hyperlink_rules;
  std::reverse(macro_rules.begin(), macro_rules.end());
  std::reverse(link_rules.begin(), link_rules.end());
  elder_terms::set_macro_rules(&store, std::move(macro_rules));
  elder_terms::set_hyperlink_actions(&store, true, std::move(link_rules));
  const auto saved = elder_terms::save_local_connection_profile(
      directory, path, "Ordered", store);
  expect(saved.saved, "rule priority change should save");
  const auto contents = read_file(path);
  expect(contents.find("[macro.second]") < contents.find("[macro.first]") &&
             contents.find("[hyperlink.second]") < contents.find("[hyperlink.first]") &&
             contents.find("custom_first=keep") != std::string::npos &&
             contents.find("custom_link=keep") != std::string::npos &&
             contents.find("# Second rule comment") != std::string::npos &&
             contents.find("# Profile comment") != std::string::npos,
         "priority order and unknown keys must persist together");
  std::filesystem::remove_all(directory);
}

static void test_remote_save_preserves_keys_and_rejects_wrong_kind() {
  const auto directory = temporary_directory();
  const auto original = directory / "Remote.ini";
  write_file(original, "# Keep remote comment\n[general]\ntype=ssh\nconnection_id=abc\n"
                       "[ssh]\naddress=old.example\nport=22\ncustom=keep\n"
                       "[terminal]\nscrollback_lines=4321\n");
  auto store = elder_terms::create_settings_store(
      elder_terms::ssh_connection_setting_definitions());
  expect(elder_terms::set_explicit_setting_value(
             &store, elder_terms::ssh_address_setting_key(),
             std::string("new.example")), "SSH address should be accepted");
  const auto saved = elder_terms::save_remote_connection_profile(
      directory, original, "Remote", "ssh", store);
  expect(saved.saved, "existing SSH connection should save");
  const auto contents = read_file(original);
  expect(contents.find("address=new.example") != std::string::npos &&
             contents.find("port=22") != std::string::npos &&
             contents.find("custom=keep") != std::string::npos &&
             contents.find("scrollback_lines=4321") != std::string::npos &&
             contents.find("# Keep remote comment") != std::string::npos,
         "remote save should preserve unedited data");
  expect(!elder_terms::save_remote_connection_profile(
              directory, original, "Remote", "telnet", store).saved &&
             !elder_terms::save_remote_connection_profile(
              directory, original, "Renamed", "ssh", store).saved,
         "remote save should reject kind changes and renames");
  std::filesystem::remove_all(directory);
}

static void test_new_remote_profile_validates_and_keeps_inheritance() {
  const auto directory = temporary_directory();
  auto store = elder_terms::create_settings_store(
      elder_terms::serial_connection_setting_definitions());
  expect(elder_terms::set_explicit_setting_value(
             &store, elder_terms::serial_device_setting_key(),
             std::string("/dev/ttyUSB0")), "serial device should be accepted");
  const auto saved = elder_terms::save_remote_connection_profile(
      directory, std::nullopt, "日本語", "serial", store);
  expect(saved.saved, "new serial profile should save");
  const auto contents = read_file(saved.path);
  expect(contents.find("type=serial") != std::string::npos &&
             contents.find("device=/dev/ttyUSB0") != std::string::npos &&
             contents.find("baudrate=") == std::string::npos,
         "new profile should omit inherited serial values");
  expect(!elder_terms::save_remote_connection_profile(
              directory, std::nullopt, "日本語", "serial", store).saved &&
             !elder_terms::save_remote_connection_profile(
              directory, std::nullopt, "Wrong", "local", store).saved,
         "duplicate and unsupported connection kinds should be rejected");
  std::filesystem::remove_all(directory);
}

static void test_ftp_profile_preserves_existing_values() {
  const auto directory = temporary_directory();
  const auto original = directory / "FTP.ini";
  write_file(original, "# Preserve FTP settings\n[general]\ntype=ftp\n"
                       "[ftp]\naddress=old.example\nport=2121\ncustom=keep\n"
                       "[terminal]\nscrollback_lines=1234\n");
  auto store = elder_terms::create_settings_store(
      elder_terms::ftp_connection_setting_definitions());
  expect(elder_terms::set_explicit_setting_value(
             &store, elder_terms::ftp_address_setting_key(),
             std::string("new.example")), "FTP address should be accepted");
  const auto saved = elder_terms::save_remote_connection_profile(
      directory, original, "FTP", "ftp", store);
  expect(saved.saved, "existing FTP connection should save");
  const auto contents = read_file(original);
  expect(contents.find("address=new.example") != std::string::npos &&
             contents.find("port=2121") != std::string::npos &&
             contents.find("custom=keep") != std::string::npos &&
             contents.find("scrollback_lines=1234") != std::string::npos &&
             contents.find("# Preserve FTP settings") != std::string::npos,
         "FTP save should preserve unrelated and unedited settings");
  std::filesystem::remove_all(directory);
}

static void test_http_and_webdav_profiles_preserve_existing_values() {
  const auto directory = temporary_directory();
  for (const auto &kind : {std::string("http"), std::string("webdav")}) {
    const auto original = directory / (kind + ".ini");
    write_file(original, "# Keep web settings\n[general]\ntype=" + kind +
                         "\n[" + kind + "]\ncustom=keep\n"
                         "[terminal]\nscrollback_lines=1234\n");
    auto store = elder_terms::create_settings_store(
        kind == "http" ? elder_terms::http_connection_setting_definitions()
                       : elder_terms::webdav_connection_setting_definitions());
    const auto key = kind == "http" ? elder_terms::http_setting_key("base_url")
                                     : elder_terms::webdav_setting_key("address");
    const auto value = kind == "http" ? "https://example.test/files/" : "example.test";
    expect(elder_terms::set_explicit_setting_value(&store, key, std::string(value)),
           "web connection value should be accepted");
    const auto saved = elder_terms::save_remote_connection_profile(
        directory, original, kind, kind, store);
    expect(saved.saved, "existing HTTP or WebDAV connection should save");
    const auto contents = read_file(original);
    expect(contents.find(std::string(kind == "http" ? "base_url=" : "address=") + value) != std::string::npos &&
               contents.find("custom=keep") != std::string::npos &&
               contents.find("scrollback_lines=1234") != std::string::npos &&
               contents.find("# Keep web settings") != std::string::npos,
           "web save should preserve unedited settings");
  }
  std::filesystem::remove_all(directory);
}

static void test_http_profile_rejects_page_outside_base_url() {
  const auto directory = temporary_directory();
  auto store = elder_terms::create_settings_store(
      elder_terms::http_connection_setting_definitions());
  expect(elder_terms::set_explicit_setting_value(
             &store, elder_terms::http_setting_key("base_url"),
             std::string("https://example.test/files/")) &&
             elder_terms::set_explicit_setting_value(
                 &store, elder_terms::http_setting_key("start_url"),
                 std::string("https://other.test/")),
         "individual HTTP values should be accepted");
  expect(!elder_terms::save_remote_connection_profile(
              directory, std::nullopt, "Outside", "http", store).saved &&
             !std::filesystem::exists(directory / "Outside.ini"),
         "HTTP start page outside the base URL must not be saved");
  std::filesystem::remove_all(directory);
}

static void test_smb_profile_save_and_version_validation() {
  const auto directory = temporary_directory();
  auto store = elder_terms::create_settings_store(
      elder_terms::smb_connection_setting_definitions());
  expect(elder_terms::set_explicit_setting_value(
             &store, elder_terms::smb_setting_key("address"),
             std::string("server.example")) &&
             elder_terms::set_explicit_setting_value(
                 &store, elder_terms::smb_setting_key("version"),
                 std::string("2")) &&
             elder_terms::set_explicit_setting_value(
                 &store, elder_terms::smb_setting_key("require_encryption"), true),
         "SMB fields should accept individually valid values");
  expect(!elder_terms::save_remote_connection_profile(
              directory, std::nullopt, "SMB", "smb", store).saved,
         "SMB2 with required encryption must not save");
  expect(elder_terms::set_explicit_setting_value(
             &store, elder_terms::smb_setting_key("version"),
             std::string("3")), "SMB3 must be editable");
  const auto saved = elder_terms::save_remote_connection_profile(
      directory, std::nullopt, "SMB", "smb", store);
  expect(saved.saved, "SMB3 profile should save");
  const auto contents = read_file(saved.path);
  expect(contents.find("type=smb") != std::string::npos &&
             contents.find("version=3") != std::string::npos &&
             contents.find("require_encryption=true") != std::string::npos,
         "SMB3 settings must persist");
  std::filesystem::remove_all(directory);
}

static void test_nfs_profile_save_and_export_validation() {
  const auto directory = temporary_directory();
  auto store = elder_terms::create_settings_store(
      elder_terms::nfs_connection_setting_definitions());
  expect(elder_terms::set_explicit_setting_value(
             &store, elder_terms::nfs_setting_key("address"),
             std::string("server.example")) &&
             elder_terms::set_explicit_setting_value(
                 &store, elder_terms::nfs_setting_key("discover_exports"), false),
         "NFS fields should accept individually valid values");
  expect(!elder_terms::save_remote_connection_profile(
              directory, std::nullopt, "NFS", "nfs", store).saved,
         "NFS without discovery or a configured export must not save");
  expect(elder_terms::set_explicit_setting_value(
             &store, elder_terms::nfs_setting_key("known_exports"),
             std::vector<std::string>{"/data", "/研究"}) &&
             elder_terms::set_explicit_setting_value(
                 &store, elder_terms::nfs_setting_key("supplementary_gids"),
                 std::vector<std::string>{"10", "20"}),
         "NFS lists should accept valid paths and group IDs");
  const auto saved = elder_terms::save_remote_connection_profile(
      directory, std::nullopt, "NFS", "nfs", store);
  expect(saved.saved, "NFS profile should save");
  const auto contents = read_file(saved.path);
  expect(contents.find("type=nfs") != std::string::npos &&
             contents.find("discover_exports=false") != std::string::npos &&
             contents.find("known_exports=/data;/研究;") != std::string::npos &&
             contents.find("supplementary_gids=10;20;") != std::string::npos,
         "NFS lists and discovery setting must persist");
  std::filesystem::remove_all(directory);
}

int main() {
  test_save_local_preserves_unedited_values();
  test_rejects_collision_traversal_and_nonlocal();
  test_saves_new_local_and_unicode_path();
  test_new_profile_omits_inherited_values();
  test_clear_local_override_restores_inheritance();
  test_shared_connection_settings_are_saved_and_inherited();
  test_connection_macro_and_link_rules_are_saved();
  test_global_settings_keep_unknown_keys();
  test_duplicate_rule_identifiers_do_not_write_profiles();
  test_rule_priority_order_survives_save_and_reload();
  test_remote_save_preserves_keys_and_rejects_wrong_kind();
  test_new_remote_profile_validates_and_keeps_inheritance();
  test_ftp_profile_preserves_existing_values();
  test_http_and_webdav_profiles_preserve_existing_values();
  test_http_profile_rejects_page_outside_base_url();
  test_smb_profile_save_and_version_validation();
  test_nfs_profile_save_and_export_validation();
}
