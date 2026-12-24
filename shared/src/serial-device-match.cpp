// elder-terms: A terminal application, inspired by personal computing in the 1990s.
// Copyright (c) Kouji Matsui. (@kekyo@mi.kekyo.net)
// Under MIT.
// https://github.com/kekyo/elder-terms/

#include <elder-terms/serial-device.h>

namespace elder_terms {

std::string serial_device_match_mode_to_string(SerialDeviceMatchMode mode) {
  if (mode == SerialDeviceMatchMode::stable_id) {
    return "by-id";
  }
  if (mode == SerialDeviceMatchMode::physical_port) {
    return "by-path";
  }
  return "path";
}

std::optional<SerialDeviceMatchMode>
parse_serial_device_match_mode(const std::string &value) {
  if (value == "path") {
    return SerialDeviceMatchMode::exact_path;
  }
  if (value == "by-id") {
    return SerialDeviceMatchMode::stable_id;
  }
  if (value == "by-path") {
    return SerialDeviceMatchMode::physical_port;
  }
  return std::nullopt;
}

} // namespace elder_terms
