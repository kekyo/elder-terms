// elder-terms: A terminal application, inspired by personal computing in the 1990s.
// Copyright (c) Kouji Matsui. (@kekyo@mi.kekyo.net)
// Under MIT.
// https://github.com/kekyo/elder-terms/

#include <elder-terms/key-binding.h>

#include <algorithm>
#include <array>
#include <charconv>
#include <vector>

namespace elder_terms {

static constexpr GdkModifierType shift_mask = 1u;
static constexpr GdkModifierType control_mask = 4u;
static constexpr GdkModifierType alt_mask = 8u;
static constexpr GdkModifierType super_mask = 1u << 26;
static constexpr GdkModifierType supported_mask =
    shift_mask | control_mask | alt_mask | super_mask;

static std::string trim_ascii_whitespace(const std::string &text) {
  const auto first = std::find_if_not(text.begin(), text.end(), [](char value) {
    return g_ascii_isspace(static_cast<guchar>(value)) != FALSE;
  });
  const auto last = std::find_if_not(text.rbegin(), text.rend(), [](char value) {
    return g_ascii_isspace(static_cast<guchar>(value)) != FALSE;
  }).base();
  return first < last ? std::string(first, last) : std::string();
}

static std::string ascii_lower(std::string text) {
  std::transform(text.begin(), text.end(), text.begin(), [](char value) {
    return static_cast<char>(g_ascii_tolower(static_cast<guchar>(value)));
  });
  return text;
}

static std::optional<GdkModifierType> modifier_for_token(const std::string &text) {
  if (text == "shift") return shift_mask;
  if (text == "ctrl") return control_mask;
  if (text == "alt") return alt_mask;
  if (text == "super") return super_mask;
  return std::nullopt;
}

static guint keyval_for_name(const std::string &text) {
  const auto name = ascii_lower(text);
  if (name.size() == 1) {
    const auto character = static_cast<unsigned char>(name.front());
    if (g_ascii_isalnum(character) ||
        std::string("=+-.,;/\\'[]` ").find(character) != std::string::npos)
      return character;
  }
  constexpr std::array<std::pair<const char *, guint>, 24> named{{
      {"equal", '='}, {"minus", '-'}, {"plus", '+'}, {"space", ' '},
      {"tab", 0xff09}, {"return", 0xff0d}, {"enter", 0xff0d},
      {"escape", 0xff1b}, {"esc", 0xff1b}, {"backspace", 0xff08},
      {"delete", 0xffff}, {"insert", 0xff63}, {"home", 0xff50},
      {"end", 0xff57}, {"page_up", 0xff55}, {"page_down", 0xff56},
      {"prior", 0xff55}, {"next", 0xff56}, {"left", 0xff51},
      {"up", 0xff52}, {"right", 0xff53}, {"down", 0xff54},
      {"break", 0xff6b}, {"pause", 0xff13},
  }};
  for (const auto &[candidate, keyval] : named)
    if (name == candidate) return keyval;
  if (name.size() >= 2 && name.front() == 'f') {
    int number = 0;
    const auto [end, error] = std::from_chars(
        name.data() + 1, name.data() + name.size(), number);
    if (error == std::errc{} && end == name.data() + name.size() &&
        number >= 1 && number <= 24)
      return static_cast<guint>(0xffbe + number - 1);
  }
  return 0;
}

KeyBindingParseResult parse_key_binding(const std::string &text) {
  const auto trimmed = trim_ascii_whitespace(text);
  if (trimmed.empty()) return {};
  std::vector<std::string> tokens;
  std::size_t start = 0;
  for (std::size_t index = 0; index <= trimmed.size(); ++index) {
    if (index != trimmed.size() && trimmed[index] != '+' && trimmed[index] != '-')
      continue;
    tokens.push_back(trim_ascii_whitespace(trimmed.substr(start, index - start)));
    start = index + 1;
  }
  if (std::any_of(tokens.begin(), tokens.end(),
                  [](const std::string &token) { return token.empty(); }))
    return {.binding = std::nullopt, .error = "contains an empty token"};
  GdkModifierType modifiers = 0;
  for (std::size_t index = 0; index + 1 < tokens.size(); ++index) {
    const auto modifier = modifier_for_token(ascii_lower(tokens[index]));
    if (!modifier) return {.binding = std::nullopt,
                           .error = "contains an unknown modifier: " + tokens[index]};
    if ((modifiers & *modifier) != 0)
      return {.binding = std::nullopt,
              .error = "contains a duplicate modifier: " + tokens[index]};
    modifiers |= *modifier;
  }
  if (modifier_for_token(ascii_lower(tokens.back())))
    return {.binding = std::nullopt, .error = "does not contain a key"};
  const auto keyval = keyval_for_name(tokens.back());
  if (keyval == 0)
    return {.binding = std::nullopt,
            .error = "contains an unknown key: " + tokens.back()};
  return {.binding = KeyBinding{.keyval = keyval, .modifiers = modifiers},
          .error = {}};
}

bool global_hotkey_text_is_valid(const std::string &text, std::string *reason) {
  const auto parsed = parse_key_binding(text);
  if (!parsed.error.empty()) {
    if (reason) *reason = parsed.error;
    return false;
  }
  if (parsed.binding && parsed.binding->modifiers == 0) {
    if (reason) *reason = "must include Ctrl, Shift, Alt, or Super";
    return false;
  }
  return true;
}

bool key_bindings_equal(const KeyBinding &left, const KeyBinding &right) {
  return left.keyval == right.keyval && left.modifiers == right.modifiers;
}

bool key_binding_matches(const KeyBinding &binding, guint keyval,
                         GdkModifierType modifiers) {
  const auto lower = [](guint value) {
    return value >= 'A' && value <= 'Z' ? value + ('a' - 'A') : value;
  };
  return lower(binding.keyval) == lower(keyval) &&
         binding.modifiers == (modifiers & supported_mask);
}

} // namespace elder_terms
