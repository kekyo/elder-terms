// elder-terms: A terminal application, inspired by personal computing in the 1990s.
// Copyright (c) Kouji Matsui. (@kekyo@mi.kekyo.net)
// Under MIT.
// https://github.com/kekyo/elder-terms/

#include "../src/wx-connection-list.h"

#include <cassert>

int main() {
  const std::vector<elder_terms::ConnectionProfile> profiles = {
      {"Work", "Work.ini"},
      {"Work (2)", "Work (2).ini"},
      {"Work (3)", "Work (3).ini"},
  };
  assert(elder_terms::next_connection_copy_name("Work", profiles) == "Work (4)");
  assert(elder_terms::next_connection_copy_name("Other", profiles) == "Other (2)");
}
