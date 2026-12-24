// elder-terms: A terminal application, inspired by personal computing in the 1990s.
// Copyright (c) Kouji Matsui. (@kekyo@mi.kekyo.net)
// Under MIT.
// https://github.com/kekyo/elder-terms/

#include <elder-terms/settings/hyperlink-settings.h>

namespace elder_terms {

const char *hyperlink_recognition_source_to_string(
    HyperlinkRecognitionSource source) {
  return source == HyperlinkRecognitionSource::terminal_text
             ? "terminal-text"
             : "osc8";
}

std::optional<HyperlinkRecognitionSource>
hyperlink_recognition_source_from_string(const std::string &value) {
  if (value == "osc8") {
    return HyperlinkRecognitionSource::osc8;
  }
  if (value == "terminal-text") {
    return HyperlinkRecognitionSource::terminal_text;
  }
  return std::nullopt;
}

const char *hyperlink_path_validation_to_string(
    HyperlinkPathValidation validation) {
  return validation == HyperlinkPathValidation::existing_local_path
             ? "existing-local-path"
             : "none";
}

std::optional<HyperlinkPathValidation>
hyperlink_path_validation_from_string(const std::string &value) {
  if (value == "none") {
    return HyperlinkPathValidation::none;
  }
  if (value == "existing-local-path") {
    return HyperlinkPathValidation::existing_local_path;
  }
  return std::nullopt;
}

} // namespace elder_terms
