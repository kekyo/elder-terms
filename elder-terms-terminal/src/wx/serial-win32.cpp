// elder-terms: A terminal application, inspired by personal computing in the 1990s.
// Copyright (c) Kouji Matsui. (@kekyo@mi.kekyo.net)
// Under MIT.
// https://github.com/kekyo/elder-terms/

#include "serial-win32.h"

#include <algorithm>
#include <array>
#include <system_error>
#include <utility>

namespace elder_terms {

static std::system_error port_error(const char *operation) {
  return std::system_error(static_cast<int>(GetLastError()), std::system_category(), operation);
}

struct Win32Port {
  HANDLE handle = INVALID_HANDLE_VALUE;

  ~Win32Port() { close(); }

  void close() {
    if (handle != INVALID_HANDLE_VALUE)
      CloseHandle(std::exchange(handle, INVALID_HANDLE_VALUE));
  }

  void open(const SerialConnectionSettings &settings) {
    const auto &name = settings.device;
    if (name.size() < 4 || name.size() > 8 ||
        g_ascii_strncasecmp(name.c_str(), "COM", 3) != 0 || name[3] == '0' ||
        name.find_first_not_of("0123456789", 3) != std::string::npos)
      throw std::runtime_error("Specify a COM port, for example COM3");
    if (settings.carrier_detect != SerialCarrierDetect::ignore || settings.device_usb_serial)
      throw std::runtime_error("Modem monitoring and USB serial matching are unavailable on Windows");

    const std::wstring port(name.begin(), name.end());
    std::array<wchar_t, 1024> device{};
    if (!QueryDosDeviceW(port.c_str(), device.data(), device.size()))
      throw port_error("Find serial port");
    handle = CreateFileW((L"\\\\.\\" + port).c_str(), GENERIC_READ | GENERIC_WRITE, 0,
                         nullptr, OPEN_EXISTING, FILE_FLAG_OVERLAPPED, nullptr);
    if (handle == INVALID_HANDLE_VALUE) throw port_error("Open serial port");

    DCB state{};
    state.DCBlength = sizeof(state);
    if (!GetCommState(handle, &state)) throw port_error("Read serial settings");
    state.BaudRate = static_cast<DWORD>(settings.baudrate);
    state.ByteSize = static_cast<BYTE>(settings.bits);
    state.StopBits = settings.stop_bit == 2 ? TWOSTOPBITS : ONESTOPBIT;
    state.Parity = settings.parity == SerialParity::odd ? ODDPARITY :
                   settings.parity == SerialParity::even ? EVENPARITY : NOPARITY;
    state.fBinary = TRUE;
    state.fParity = settings.parity != SerialParity::none;
    state.fNull = FALSE;
    state.fErrorChar = FALSE;
    state.fAbortOnError = FALSE;
    state.fDsrSensitivity = FALSE;
    state.fOutxDsrFlow = FALSE;
    state.fDtrControl = DTR_CONTROL_ENABLE;
    state.fOutxCtsFlow = settings.flow_control == SerialFlowControl::hard;
    state.fRtsControl = state.fOutxCtsFlow ? RTS_CONTROL_HANDSHAKE : RTS_CONTROL_ENABLE;
    state.fInX = state.fOutX = settings.flow_control == SerialFlowControl::xon;
    state.XonChar = 0x11;
    state.XoffChar = 0x13;
    if (!SetCommState(handle, &state)) throw port_error("Apply serial settings");

    // Keep an idle read pending. Complete a burst after the last character.
    COMMTIMEOUTS timeouts{};
    timeouts.ReadIntervalTimeout = 5;
    if (!SetCommTimeouts(handle, &timeouts)) throw port_error("Set serial timeouts");
  }

  cardio::promise<void> write(std::span<const unsigned char> bytes, cardio::cancellation stop) {
    while (!bytes.empty()) {
      const auto count = co_await cardio::win32::write(handle, std::as_bytes(bytes), stop);
      if (!count) throw std::runtime_error("Serial write made no progress");
      bytes = bytes.subspan(count);
    }
  }
};

static cardio::promise<TerminalTransport> open_serial(SerialConnectionSettings settings,
    cardio::cancellation stop) {
  stop.throw_if_cancellation_requested();
  auto port = std::make_shared<Win32Port>();
  port->open(settings);
  TerminalTransport transport;
  transport.read = [port](std::span<unsigned char> bytes, cardio::cancellation cancel) {
    return cardio::win32::read(port->handle, std::as_writable_bytes(bytes), cancel);
  };
  transport.write = [port](std::span<const unsigned char> bytes, cardio::cancellation cancel) {
    return port->write(bytes, cancel);
  };
  transport.resize = [](std::size_t, std::size_t, cardio::cancellation) {
    return cardio::resolved();
  };
  transport.close = [port] {
    port->close();
    return cardio::resolved();
  };
  co_return transport;
}

TerminalTransportRequest make_win32_serial_request(const SerialConnectionSettings &settings) {
  TerminalTransportRequest request;
  request.open = [settings](std::size_t, std::size_t, cardio::cancellation stop) {
    return open_serial(settings, stop);
  };
  return request;
}

}
