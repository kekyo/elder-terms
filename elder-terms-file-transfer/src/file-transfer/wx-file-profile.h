// elder-terms: A terminal application, inspired by personal computing in the 1990s.
// Copyright (c) Kouji Matsui. (@kekyo@mi.kekyo.net)
// Under MIT.
// https://github.com/kekyo/elder-terms/

#pragma once

#include <filesystem>
#include <functional>
#include <string>
#include <memory>

namespace elder_terms {

struct SettingsStore;
class AuthenticatedSshTransport;
class WxTransferWindow;

/**
 * Presents the SFTP window for an SSH tab. Its lifetime is independent of the tab.
 * @param slot Handle shared by the tab and the transfer window until it closes.
 * @param store Current SSH connection settings.
 * @param known_hosts Host-key database to use if a fresh connection is required.
 * @param transport Existing authenticated connection, if still available.
 */
void show_wx_shell_sftp(const std::shared_ptr<WxTransferWindow *> &slot, const SettingsStore &store,
                        const std::string &known_hosts, std::shared_ptr<AuthenticatedSshTransport> transport);

/**
 * Opens a standalone file connection using its saved or edited settings.
 * @param path UTF-8 connection INI file, in native path representation.
 * @param defaults Global settings file supplying inherited fields.
 * @param draft Effective trial settings, or nullptr to read the saved profile.
 * @param known_hosts Optional SSH known-hosts path supplied by the session owner.
 * @param closed Called after all transfer and connection operations have stopped.
 * @returns False for a profile that should be handled by the terminal.
 */
bool open_wx_file_profile(const std::filesystem::path &path, const std::filesystem::path &defaults,
                          const SettingsStore *draft, const std::string &known_hosts,
                          std::function<void()> closed);

}
