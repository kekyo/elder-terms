// elder-terms: A terminal application, inspired by personal computing in the 1990s.
// Copyright (c) Kouji Matsui. (@kekyo@mi.kekyo.net)
// Under MIT.
// https://github.com/kekyo/elder-terms/

#pragma once

#include <filesystem>
#include <functional>

class wxFrame;

namespace elder_terms {

struct LocalShellConnectionSettings;

/**
 * Creates the local connection list and settings editor.
 * @param root Configuration directory containing global.ini and connections/.
 * An empty path selects the user's configuration directory.
 * @param connect Opens a shell and returns whether startup succeeded.
 * @return A wx-owned top-level frame. The caller controls its visibility.
 */
wxFrame *create_local_launcher(const std::filesystem::path &root,
    std::function<bool(const LocalShellConnectionSettings &)> connect);

}
