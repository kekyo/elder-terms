// elder-terms: A terminal application, inspired by personal computing in the 1990s.
// Copyright (c) Kouji Matsui. (@kekyo@mi.kekyo.net)
// Under MIT.
// https://github.com/kekyo/elder-terms/

#include "settings-key-file-write.h"

namespace elder_terms {

void set_key_file_value(GKeyFile *key_file, const SettingEntry &entry) {
  const char *section = entry.definition.key.section.c_str();
  const char *name = entry.definition.key.name.c_str();

  if (entry.invalid_raw_value && !entry.validation_error.empty()) {
    g_key_file_set_value(key_file, section, name, entry.invalid_raw_value->c_str());
    return;
  }
  if (const auto *integer = std::get_if<gint64>(&entry.value)) {
    g_key_file_set_integer(key_file, section, name,
                           static_cast<gint>(*integer));
    return;
  }
  if (const auto *number = std::get_if<gdouble>(&entry.value)) {
    g_key_file_set_double(key_file, section, name, *number);
    return;
  }
  if (const auto *text = std::get_if<std::string>(&entry.value)) {
    g_key_file_set_string(key_file, section, name, text->c_str());
    return;
  }

  if (const auto *list = std::get_if<std::vector<std::string>>(&entry.value)) {
    std::vector<const char *> values;
    values.reserve(list->size() + 1);
    for (const auto &value : *list) {
      values.push_back(value.c_str());
    }
    values.push_back(nullptr);
    g_key_file_set_string_list(key_file, section, name, values.data(),
                               list->size());
    return;
  }
  g_key_file_set_boolean(key_file, section, name,
                         std::get<bool>(entry.value) ? TRUE : FALSE);
}

static void set_key_file_macro_rule(GKeyFile *key_file, const MacroRule &rule) {
  const std::string group = "macro." + rule.id;
  g_key_file_set_string(key_file, group.c_str(), "regex", rule.pattern.c_str());
  if (const auto *send = std::get_if<MacroSendAction>(&rule.action)) {
    g_key_file_set_string(key_file, group.c_str(), "send", send->text.c_str());
    return;
  }

  const auto &command = std::get<MacroCommandAction>(rule.action);
  g_key_file_set_string(key_file, group.c_str(), "command", command.command.c_str());
  if (command.arguments.empty()) return;
  std::vector<const gchar *> arguments;
  arguments.reserve(command.arguments.size());
  for (const std::string &argument : command.arguments) arguments.push_back(argument.c_str());
  g_key_file_set_string_list(key_file, group.c_str(), "arguments",
                             arguments.data(), arguments.size());
}

static void set_key_file_hyperlink_rule(GKeyFile *key_file, const HyperlinkActionRule &rule) {
  const std::string group = "hyperlink." + rule.id;
  g_key_file_set_string(key_file, group.c_str(), "source",
                        hyperlink_recognition_source_to_string(rule.recognition_source));
  g_key_file_set_string(key_file, group.c_str(), "regex", rule.pattern.c_str());
  g_key_file_set_string(key_file, group.c_str(), "command", rule.command.c_str());
  g_key_file_set_boolean(key_file, group.c_str(), "whole_token", rule.whole_token);
  if (!rule.arguments.empty()) {
    std::vector<const gchar *> arguments;
    arguments.reserve(rule.arguments.size());
    for (const std::string &argument : rule.arguments) arguments.push_back(argument.c_str());
    g_key_file_set_string_list(key_file, group.c_str(), "arguments",
                               arguments.data(), arguments.size());
  }
  if (rule.path_validation != HyperlinkPathValidation::none) {
    g_key_file_set_string(key_file, group.c_str(), "path_validation",
                          hyperlink_path_validation_to_string(rule.path_validation));
    g_key_file_set_string(key_file, group.c_str(), "path", rule.path_template.c_str());
  }
}

void write_macro_rules_to_key_file(GKeyFile *key_file, const SettingsStore &store) {
  for (const MacroRule &rule : store.macro_rules) {
    set_key_file_macro_rule(key_file, rule);
  }
}

void write_hyperlink_rules_to_key_file(GKeyFile *key_file, const SettingsStore &store) {
  if (store.hyperlink_settings_configured) {
    g_key_file_set_boolean(key_file, "hyperlink", "enabled",
                           store.hyperlink_actions_enabled ? TRUE : FALSE);
    for (const HyperlinkActionRule &rule : store.hyperlink_rules) {
      set_key_file_hyperlink_rule(key_file, rule);
    }
  }
}

} // namespace elder_terms
