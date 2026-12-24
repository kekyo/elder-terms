// elder-terms: A terminal application, inspired by personal computing in the 1990s.
// Copyright (c) Kouji Matsui. (@kekyo@mi.kekyo.net)
// Under MIT.
// https://github.com/kekyo/elder-terms/

#include <elder-terms/settings/settings-store.h>
#include "settings-key-file-read.h"

#include <algorithm>
#include <utility>

namespace elder_terms {

static void warn_invalid_macro(std::vector<std::string> *warnings,
                               const std::string &group,
                               const std::string &reason) {
  warnings->push_back("Warning: invalid macro [" + group + "]: " + reason +
                      "; ignoring rule");
}

static std::vector<MacroRule>
load_macro_rules_from_key_file(GKeyFile *key_file,
                               std::vector<std::string> *warnings) {
  std::vector<MacroRule> rules;
  gsize group_count = 0;
  gchar **groups = g_key_file_get_groups(key_file, &group_count);
  for (gsize group_index = 0; group_index < group_count; ++group_index) {
    const std::string group = groups[group_index];
    constexpr char prefix[] = "macro.";
    if (!group.starts_with(prefix)) {
      continue;
    }

    MacroRule rule;
    rule.id = group.substr(sizeof(prefix) - 1);
    std::string reason;
    if (!macro_rule_id_is_valid(rule.id, &reason)) {
      warn_invalid_macro(warnings, group, reason);
      continue;
    }
    const bool duplicate =
        std::any_of(rules.begin(), rules.end(), [&rule](const MacroRule &other) {
          return other.id == rule.id;
        });
    if (duplicate) {
      warn_invalid_macro(warnings, group, "identifier is duplicated");
      continue;
    }

    const bool has_regex =
        g_key_file_has_key(key_file, group.c_str(), "regex", nullptr);
    const bool has_send =
        g_key_file_has_key(key_file, group.c_str(), "send", nullptr);
    const bool has_command =
        g_key_file_has_key(key_file, group.c_str(), "command", nullptr);
    const bool has_arguments =
        g_key_file_has_key(key_file, group.c_str(), "arguments", nullptr);
    if (!has_regex) {
      warn_invalid_macro(warnings, group, "missing regex");
      continue;
    }
    if (has_send == has_command) {
      warn_invalid_macro(
          warnings, group,
          "exactly one of send or command must be specified");
      continue;
    }
    if (has_send && has_arguments) {
      warn_invalid_macro(warnings, group,
                         "arguments may be used only with command");
      continue;
    }

    GError *error = nullptr;
    rule.pattern = key_file_string(key_file, group, "regex", &error);
    if (error != nullptr) {
      warn_invalid_macro(warnings, group, glib_error_message(error));
      g_clear_error(&error);
      continue;
    }

    if (has_send) {
      const std::string text =
          key_file_string(key_file, group, "send", &error);
      if (error == nullptr) {
        rule.action = MacroSendAction{.text = text};
      }
    } else {
      MacroCommandAction action{
          .command = key_file_string(key_file, group, "command", &error),
          .arguments = {},
      };
      if (error == nullptr && has_arguments) {
        gsize argument_count = 0;
        gchar **arguments = g_key_file_get_string_list(
            key_file, group.c_str(), "arguments", &argument_count, &error);
        if (arguments != nullptr) {
          action.arguments.reserve(argument_count);
          for (gsize index = 0; index < argument_count; ++index) {
            action.arguments.emplace_back(arguments[index]);
          }
          g_strfreev(arguments);
        }
      }
      if (error == nullptr) {
        rule.action = std::move(action);
      }
    }

    if (error != nullptr) {
      warn_invalid_macro(warnings, group, glib_error_message(error));
      g_clear_error(&error);
      continue;
    }
    if (!macro_rule_is_valid(rule, &reason)) {
      warn_invalid_macro(warnings, group, reason);
      continue;
    }
    rules.push_back(std::move(rule));
  }
  g_strfreev(groups);
  return rules;
}

static void warn_invalid_hyperlink(std::vector<std::string> *warnings,
                                   const std::string &group,
                                   const std::string &reason) {
  warnings->push_back("Warning: invalid hyperlink [" + group + "]: " +
                      reason + "; ignoring rule");
}

static std::vector<HyperlinkActionRule>
load_hyperlink_rules_from_key_file(GKeyFile *key_file,
                                   std::vector<std::string> *warnings) {
  std::vector<HyperlinkActionRule> rules;
  gsize group_count = 0;
  gchar **groups = g_key_file_get_groups(key_file, &group_count);
  for (gsize group_index = 0; group_index < group_count; ++group_index) {
    const std::string group = groups[group_index];
    constexpr char prefix[] = "hyperlink.";
    if (!group.starts_with(prefix)) {
      continue;
    }

    HyperlinkActionRule rule;
    rule.id = group.substr(sizeof(prefix) - 1);
    std::string reason;
    if (!hyperlink_action_rule_id_is_valid(rule.id, &reason)) {
      warn_invalid_hyperlink(warnings, group, reason);
      continue;
    }
    const bool duplicate = std::any_of(
        rules.begin(), rules.end(), [&rule](const HyperlinkActionRule &other) {
          return other.id == rule.id;
        });
    if (duplicate) {
      warn_invalid_hyperlink(warnings, group, "identifier is duplicated");
      continue;
    }

    const bool has_regex =
        g_key_file_has_key(key_file, group.c_str(), "regex", nullptr);
    const bool has_command =
        g_key_file_has_key(key_file, group.c_str(), "command", nullptr);
    const bool has_arguments =
        g_key_file_has_key(key_file, group.c_str(), "arguments", nullptr);
    const bool has_source =
        g_key_file_has_key(key_file, group.c_str(), "source", nullptr);
    const bool has_path_validation = g_key_file_has_key(
        key_file, group.c_str(), "path_validation", nullptr);
    const bool has_path =
        g_key_file_has_key(key_file, group.c_str(), "path", nullptr);
    if (!has_regex) {
      warn_invalid_hyperlink(warnings, group, "missing regex");
      continue;
    }
    if (!has_command) {
      warn_invalid_hyperlink(warnings, group, "missing command");
      continue;
    }

    GError *error = nullptr;
    rule.pattern = key_file_string(key_file, group, "regex", &error);
    if (error == nullptr) {
      rule.command = key_file_string(key_file, group, "command", &error);
    }
    if (error == nullptr && has_arguments) {
      gsize argument_count = 0;
      gchar **arguments = g_key_file_get_string_list(
          key_file, group.c_str(), "arguments", &argument_count, &error);
      if (arguments != nullptr) {
        rule.arguments.reserve(argument_count);
        for (gsize index = 0; index < argument_count; ++index) {
          rule.arguments.emplace_back(arguments[index]);
        }
        g_strfreev(arguments);
      }
    }
    if (error == nullptr && has_source) {
      const std::string source =
          key_file_string(key_file, group, "source", &error);
      if (error == nullptr) {
        const std::optional<HyperlinkRecognitionSource> parsed =
            hyperlink_recognition_source_from_string(source);
        if (!parsed.has_value()) {
          warn_invalid_hyperlink(warnings, group,
                                 "unsupported source: " + source);
          continue;
        }
        rule.recognition_source = *parsed;
      }
    }
    if (error == nullptr && has_path_validation) {
      const std::string validation =
          key_file_string(key_file, group, "path_validation", &error);
      if (error == nullptr) {
        const std::optional<HyperlinkPathValidation> parsed =
            hyperlink_path_validation_from_string(validation);
        if (!parsed.has_value()) {
          warn_invalid_hyperlink(
              warnings, group,
              "unsupported path validation: " + validation);
          continue;
        }
        rule.path_validation = *parsed;
      }
    }
    if (error == nullptr && has_path) {
      rule.path_template =
          key_file_string(key_file, group, "path", &error);
    }
    if (error == nullptr && g_key_file_has_key(
        key_file, group.c_str(), "whole_token", nullptr)) {
      rule.whole_token = g_key_file_get_boolean(
          key_file, group.c_str(), "whole_token", &error) != FALSE;
    }
    if (error != nullptr) {
      warn_invalid_hyperlink(warnings, group, glib_error_message(error));
      g_clear_error(&error);
      continue;
    }
    if (!hyperlink_action_rule_is_valid(rule, &reason)) {
      warn_invalid_hyperlink(warnings, group, reason);
      continue;
    }
    rules.push_back(std::move(rule));
  }
  g_strfreev(groups);
  return rules;
}

static bool key_file_has_hyperlink_rule_group(GKeyFile *key_file) {
  bool found = false;
  gsize group_count = 0;
  gchar **groups = g_key_file_get_groups(key_file, &group_count);
  for (gsize group_index = 0; group_index < group_count; ++group_index) {
    if (std::string(groups[group_index]).starts_with("hyperlink.")) {
      found = true;
      break;
    }
  }
  g_strfreev(groups);
  return found;
}

static void load_hyperlink_settings_from_key_file(
    SettingsStore *store, GKeyFile *key_file,
    std::vector<std::string> *warnings) {
  const bool has_root = g_key_file_has_group(key_file, "hyperlink");
  const bool has_rules = key_file_has_hyperlink_rule_group(key_file);

  bool enabled = true;
  if (has_root &&
      g_key_file_has_key(key_file, "hyperlink", "enabled", nullptr)) {
    GError *error = nullptr;
    enabled = g_key_file_get_boolean(key_file, "hyperlink", "enabled",
                                     &error) != FALSE;
    if (error != nullptr) {
      warnings->push_back(
          "Warning: invalid hyperlink [hyperlink]: " +
          glib_error_message(error) + "; using enabled=true");
      g_clear_error(&error);
      enabled = true;
    }
  }

  store->hyperlink_actions_enabled = enabled;
  store->hyperlink_rules =
      load_hyperlink_rules_from_key_file(key_file, warnings);
  store->hyperlink_settings_configured = has_root || has_rules;
  store->hyperlink_settings_dirty = false;
}

void load_connection_rules_from_key_file(SettingsStore *store, GKeyFile *key_file,
                                         std::vector<std::string> *warnings) {
  load_hyperlink_settings_from_key_file(store, key_file, warnings);
  store->macro_rules = load_macro_rules_from_key_file(key_file, warnings);
  store->macro_rules_dirty = false;
}

} // namespace elder_terms
