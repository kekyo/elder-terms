// elder-terms: A terminal application, inspired by personal computing in the 1990s.
// Copyright (c) Kouji Matsui. (@kekyo@mi.kekyo.net)
// Under MIT.
// https://github.com/kekyo/elder-terms/

#pragma once

#include <filesystem>
#include <functional>

namespace elder_terms {

struct SettingsStore;

/**
 * Opens a standalone file connection using its saved or edited settings.
 * @param path UTF-8 connection INI file, in native path representation.
 * @param defaults Global settings file supplying inherited fields.
 * @param draft Effective trial settings, or nullptr to read the saved profile.
 * @param closed Called after all transfer and connection operations have stopped.
 * @returns False for a profile that should be handled by the terminal.
 */
bool open_wx_file_profile(const std::filesystem::path &path, const std::filesystem::path &defaults,
                          const SettingsStore *draft, std::function<void()> closed);

}
