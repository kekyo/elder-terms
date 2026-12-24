// elder-terms: A terminal application, inspired by personal computing in the 1990s.
// Copyright (c) Kouji Matsui. (@kekyo@mi.kekyo.net)
// Under MIT.
// https://github.com/kekyo/elder-terms/

#pragma once

#include <cardio.h>
#include <memory>

namespace elder_terms {

/** Event pump shared by the terminal tabs on a single wx UI thread. */
struct TerminalDispatcher {
#ifdef _WIN32
  cardio::dispatcher_group group;
  cardio::dispatcher_host_win32_auto dispatcher{group};
#else
  cardio::dispatcher_group_glib group;
  cardio::dispatcher_host_glib_auto dispatcher{group};
#endif
  ~TerminalDispatcher() { group.shutdown(); }
};

/** @returns The UI dispatcher, retained until the last terminal is destroyed. */
inline std::shared_ptr<TerminalDispatcher> terminal_dispatcher() {
  static std::weak_ptr<TerminalDispatcher> current;
  if (auto loop = current.lock()) return loop;
  auto loop = std::make_shared<TerminalDispatcher>();
  current = loop;
  return loop;
}

}
