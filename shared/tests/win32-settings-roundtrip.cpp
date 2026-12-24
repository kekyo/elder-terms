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
  std::puts("PASS local SettingsStore save/read cmd.exe /Q xterm-256color");
  return 0;
}
