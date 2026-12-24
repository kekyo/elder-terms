// elder-terms: A terminal application, inspired by personal computing in the 1990s.
// Copyright (c) Kouji Matsui. (@kekyo@mi.kekyo.net)
// Under MIT.
// https://github.com/kekyo/elder-terms/

#include <elder-terms/settings/local-session-settings.h>
#include <elder-terms/settings/settings-store-io.h>

#include <cstdio>
#include <filesystem>
#include <string>
#include <vector>

int main() {
  using namespace elder_terms;
  const auto definitions = local_shell_connection_setting_definitions();
  auto original = create_settings_store(definitions);
  const auto command = local_command_line_setting_key();
  const auto terminal_type = local_terminal_type_setting_key();
  if (!set_explicit_setting_value(&original, command, std::string("cmd.exe /Q")) ||
      !set_explicit_setting_value(&original, terminal_type, std::string("xterm-256color")))
    return 1;

  const auto path = std::filesystem::path(u8"settings-日本語.ini");
  const auto saved = save_settings(original, path);
  if (!saved.saved) {
    for (const auto &warning : saved.warnings) std::fprintf(stderr, "%s\n", warning.c_str());
    return 2;
  }

  auto *file = g_key_file_new();
  GError *error = nullptr;
  if (!g_key_file_load_from_file(file, reinterpret_cast<const char *>(u8"settings-日本語.ini"),
                                 G_KEY_FILE_NONE, &error)) {
    std::fprintf(stderr, "load error: %s\n", error ? error->message : "unknown");
    g_clear_error(&error);
    g_key_file_unref(file);
    return 3;
  }
  auto restored = create_settings_store(definitions);
  std::vector<std::string> warnings;
  load_settings_store_from_key_file(&restored, file, &warnings);
  g_key_file_unref(file);
  const auto local = local_shell_connection_settings(restored);
  if (!warnings.empty() || local.argv.size() != 2 || local.argv[0] != "cmd.exe" ||
      local.argv[1] != "/Q" || local.terminal_type != "xterm-256color" ||
      !setting_has_explicit_value(restored, command) ||
      !setting_has_explicit_value(restored, terminal_type))
    return 4;

  auto inherited = create_settings_store(definitions);
  const auto loaded = load_local_shell_settings(path, inherited);
  if (loaded.status != LocalShellSettingsLoadStatus::loaded ||
      loaded.settings.argv != local.argv ||
      loaded.settings.terminal_type != local.terminal_type ||
      !loaded.error.empty()) return 5;

  const auto missing = std::filesystem::path("missing-local-settings-probe.ini");
  std::filesystem::remove(missing);
  if (load_local_shell_settings(missing, inherited).status !=
      LocalShellSettingsLoadStatus::file_missing) return 6;

  const char *syntax_path = "syntax-local-settings-probe.ini";
  if (!g_file_set_contents(syntax_path, "[local\n", -1, nullptr) ||
      load_local_shell_settings(syntax_path, inherited).status !=
          LocalShellSettingsLoadStatus::syntax_error) return 7;

  const char *other_path = "other-local-settings-probe.ini";
  if (!g_file_set_contents(other_path,
          "[general]\ntype=ssh\n[local]\ncommand_line=cmd.exe\n", -1, nullptr) ||
      load_local_shell_settings(other_path, inherited).status !=
          LocalShellSettingsLoadStatus::connection_kind_mismatch) return 8;

  const char *invalid_path = "invalid-local-settings-probe.ini";
  if (!g_file_set_contents(invalid_path,
          "[general]\ntype=local\n[local]\ncommand_line=cmd.exe 'unterminated\n",
          -1, nullptr) ||
      load_local_shell_settings(invalid_path, inherited).status !=
          LocalShellSettingsLoadStatus::invalid_value) return 9;

  if (!set_explicit_setting_value(&inherited, terminal_type, std::string("vt100"))) return 10;
  const char *inherit_path = "inherited-local-settings-probe.ini";
  if (!g_file_set_contents(inherit_path,
          "[general]\ntype=local\n[local]\ncommand_line=cmd.exe /D\n"
          "[macro.reply]\nregex=^hello$\nsend=world\n"
          "[hyperlink]\nenabled=false\n[hyperlink.probe]\nregex=^test$\ncommand=echo\n",
          -1, nullptr)) return 11;
  const auto with_fallback = load_local_shell_settings(inherit_path, inherited);
  if (with_fallback.status != LocalShellSettingsLoadStatus::loaded ||
      with_fallback.store.macro_rules.size() != 1 ||
      with_fallback.store.macro_rules.front().id != "reply" ||
      with_fallback.store.hyperlink_actions_enabled ||
      with_fallback.store.hyperlink_rules.size() != 1 ||
      with_fallback.store.hyperlink_rules.front().id != "probe" ||
      with_fallback.settings.terminal_type != "vt100" ||
      with_fallback.settings.argv != std::vector<std::string>{"cmd.exe", "/D"} ||
      setting_value_source(with_fallback.store, terminal_type) != SettingValueSource::global ||
      setting_value_source(with_fallback.store, command) != SettingValueSource::override)
    return 12;

  auto broken = create_settings_store(definitions);
  for (auto &entry : broken.entries) {
    if (entry.definition.key.section == command.section &&
        entry.definition.key.name == command.name) {
      entry.value = std::string("cmd.exe 'unterminated");
      entry.loaded = true;
      entry.validation_error = "unterminated shell quote";
    }
  }
  const char *inherited_error_path = "inherited-error-local-settings-probe.ini";
  if (!g_file_set_contents(inherited_error_path, "[general]\ntype=local\n", -1, nullptr))
    return 13;
  const auto inherited_error = load_local_shell_settings(inherited_error_path, broken);
  if (inherited_error.status != LocalShellSettingsLoadStatus::invalid_value ||
      inherited_error.error.find("inherited") == std::string::npos) return 14;

  const auto corrected = load_local_shell_settings(inherit_path, broken);
  if (corrected.status != LocalShellSettingsLoadStatus::loaded ||
      corrected.settings.argv != std::vector<std::string>{"cmd.exe", "/D"}) return 15;

  if (load_local_shell_settings(std::filesystem::path("."), inherited).status !=
      LocalShellSettingsLoadStatus::read_error) return 16;

  std::puts("PASS local SettingsStore save/read cmd.exe /Q xterm-256color");
  return 0;
}
