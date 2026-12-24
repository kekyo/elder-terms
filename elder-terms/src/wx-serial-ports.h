// elder-terms: A terminal application, inspired by personal computing in the 1990s.
// Copyright (c) Kouji Matsui. (@kekyo@mi.kekyo.net)
// Under MIT.
// https://github.com/kekyo/elder-terms/

#pragma once

#include <string>
#include <vector>

namespace elder_terms {

/**
 * Lists COM port names reported by the current Windows device namespace.
 * @returns Sorted, unique COM names. Other platforms return an empty list.
 * @remarks This is a snapshot; call again after connecting or removing a device.
 */
std::vector<std::string> list_wx_serial_ports();

} // namespace elder_terms
