// elder-terms: A terminal application, inspired by personal computing in the 1990s.
// Copyright (c) Kouji Matsui. (@kekyo@mi.kekyo.net)
// Under MIT.
// https://github.com/kekyo/elder-terms/

#include "../src/wx-serial-ports.h"

#include <algorithm>
#include <cstdlib>
#include <stdexcept>

int main() {
  const auto ports = elder_terms::list_wx_serial_ports();
  if (!std::is_sorted(ports.begin(), ports.end()))
    throw std::runtime_error("COM ports must be sorted");
  if (std::adjacent_find(ports.begin(), ports.end()) != ports.end())
    throw std::runtime_error("COM ports must be unique");
  if (const auto *expected = std::getenv("ELDER_TERMS_TEST_COM_PORT")) {
    if (std::find(ports.begin(), ports.end(), expected) == ports.end())
      throw std::runtime_error("mapped COM port was not listed");
  }
}
