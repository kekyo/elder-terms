// elder-terms: A terminal application, inspired by personal computing in the 1990s.
// Copyright (c) Kouji Matsui. (@kekyo@mi.kekyo.net)
// Under MIT.
// https://github.com/kekyo/elder-terms/

#include "connection-catalog.h"

#include <elder-terms/settings/local-session-settings.h>

#include <chrono>
#include <filesystem>
#include <fstream>
#include <stdexcept>
#include <string>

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

int main() {
  test_save_local_preserves_unedited_values();
  test_rejects_collision_traversal_and_nonlocal();
  test_saves_new_local_and_unicode_path();
  test_new_profile_omits_inherited_values();
  test_clear_local_override_restores_inheritance();
}
