// elder-terms: A terminal application, inspired by personal computing in the 1990s.
// Copyright (c) Kouji Matsui. (@kekyo@mi.kekyo.net)
// Under MIT.
// https://github.com/kekyo/elder-terms/

#include "wx-serial-ports.h"

#include <algorithm>
#include <bit>
#include <cwchar>

#ifdef _WIN32
#include <windows.h>
#endif

namespace elder_terms {

#ifdef _WIN32
static std::vector<std::string> query_dos_com_ports() {
  std::vector<wchar_t> buffer(4096);
  for (;;) {
    const auto count = QueryDosDeviceW(nullptr, buffer.data(),
                                      static_cast<DWORD>(buffer.size()));
    if (count) break;
    if (GetLastError() != ERROR_INSUFFICIENT_BUFFER || buffer.size() >= 1 << 20)
      return {};
    buffer.resize(buffer.size() * 2);
  }
  std::vector<std::string> ports;
  for (const auto *name = buffer.data(); *name; name += std::wcslen(name) + 1) {
    if (std::wcslen(name) < 4 ||
        (name[0] != L'C' && name[0] != L'c') ||
        (name[1] != L'O' && name[1] != L'o') ||
        (name[2] != L'M' && name[2] != L'm') ||
        name[3] < L'1' || name[3] > L'9') continue;
    unsigned long number = 0;
    bool well_formed = true;
    for (auto *digit = name + 3; *digit; ++digit) {
      if (*digit < L'0' || *digit > L'9' || number > 99999) {
        well_formed = false;
        break;
      }
      number = number * 10 + static_cast<unsigned long>(*digit - L'0');
    }
    if (well_formed && number > 0)
      ports.push_back("COM" + std::to_string(number));
  }
  return ports;
}
#endif

std::vector<std::string> list_wx_serial_ports() {
#ifdef _WIN32
  std::vector<std::string> ports;
  // GetCommPorts is available on Windows 10 1803 and later. Resolve it at run
  // time so older Windows releases and Wine can still use QueryDosDeviceW.
  const auto module = GetModuleHandleW(L"KernelBase.dll");
  using GetCommPortsFunction = ULONG (WINAPI *)(PULONG, ULONG, PULONG);
  const auto get_ports = module ? std::bit_cast<GetCommPortsFunction>(
      GetProcAddress(module, "GetCommPorts")) : nullptr;
  if (get_ports) {
    ULONG count = 0;
    auto status = get_ports(nullptr, 0, &count);
    for (int attempt = 0; attempt < 3 && status == ERROR_MORE_DATA; ++attempt) {
      std::vector<ULONG> numbers(count);
      status = get_ports(numbers.data(), static_cast<ULONG>(numbers.size()), &count);
      if (status == ERROR_SUCCESS) {
        for (const auto number : numbers)
          if (number) ports.push_back("COM" + std::to_string(number));
      }
    }
  }
  if (ports.empty()) ports = query_dos_com_ports();
  std::sort(ports.begin(), ports.end());
  ports.erase(std::unique(ports.begin(), ports.end()), ports.end());
  return ports;
#else
  return {};
#endif
}

} // namespace elder_terms
