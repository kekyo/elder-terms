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
struct RemoteConnectionProfile;

/**
 * Creates the connection list and local settings editor.
 * @param root Configuration directory containing global.ini and connections/.
 * An empty path selects the user's configuration directory.
 * @param connect_local Opens a shell and returns whether startup succeeded.
 * @param connect_remote Opens a saved SSH, Telnet, or serial profile.
 * @return A wx-owned frame shown unless a configured desktop action can reveal it.
 */
wxFrame *create_local_launcher(const std::filesystem::path &root,
    std::function<bool(const LocalShellConnectionSettings &)> connect_local,
    std::function<bool(const RemoteConnectionProfile &)> connect_remote);

}
