// elder-terms: A terminal application, inspired by personal computing in the 1990s.
// Copyright (c) Kouji Matsui. (@kekyo@mi.kekyo.net)
// Under MIT.
// https://github.com/kekyo/elder-terms/

#pragma once

#include <cardio.h>
#include <cstdint>
#include <filesystem>
#include <optional>
#include <vector>

namespace elder_terms {

/** One local directory entry without following a link or reparse point. */
struct WxLocalItem {
  /** Complete local path. */
  std::filesystem::path path;
  /** True only for a real directory. */
  bool directory;
  /** True only for a real regular file. */
  bool regular;
  /** Size of a regular file in bytes, otherwise zero. */
  std::uint64_t size;
  /** Unix timestamp if provided by the local filesystem. */
  std::optional<std::int64_t> modified = {};
};

/**
 * Lists and sorts one local directory without blocking the caller dispatcher.
 * @param directory Complete path to the directory to list.
 * @param stop Cancellation signal, checked during enumeration.
 * @returns Immediate children sorted by their native path.
 * @throws std::runtime_error if enumeration fails.
 */
cardio::promise<std::vector<WxLocalItem>> list_wx_local_directory(
    std::filesystem::path directory, cardio::cancellation stop);

} // namespace elder_terms
