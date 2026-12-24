// elder-terms: A terminal application, inspired by personal computing in the 1990s.
// Copyright (c) Kouji Matsui. (@kekyo@mi.kekyo.net)
// Under MIT.
// https://github.com/kekyo/elder-terms/

#pragma once

#include "../../../shared/src/connection-runtime/win32-network.h"
#include <glib.h>
#include <filesystem>
#include <system_error>

namespace elder_terms::smb1 {

struct CloseHandleOnExit {
  void operator()(HANDLE value) const {
    if (value != INVALID_HANDLE_VALUE) CloseHandle(value);
  }
};

using OwnedHandle = std::unique_ptr<void, CloseHandleOnExit>;

struct WorkerProcess {
  OwnedHandle channel;
  OwnedHandle process;
};

static std::shared_ptr<WorkerProcess> start_worker() {
  std::wstring executable(32768, L'\0');
  const auto count = GetModuleFileNameW(nullptr, executable.data(), executable.size());
  if (!count || count == executable.size()) throw std::runtime_error("Cannot locate SMB1 worker");
  executable.resize(count);
  const auto worker = std::filesystem::path(executable).parent_path() / L"elder-terms-smb1-worker.exe";

  std::unique_ptr<gchar, decltype(&g_free)> token(g_uuid_string_random(), g_free);
  const std::string suffix(token.get());
  const auto name = LR"(\\.\pipe\elder-smb1-)" + std::wstring(suffix.begin(), suffix.end());
  auto result = std::make_shared<WorkerProcess>();
  result->channel.reset(CreateNamedPipeW(name.c_str(),
      PIPE_ACCESS_DUPLEX | FILE_FLAG_OVERLAPPED | FILE_FLAG_FIRST_PIPE_INSTANCE,
      PIPE_TYPE_BYTE | PIPE_READMODE_BYTE | PIPE_WAIT | PIPE_REJECT_REMOTE_CLIENTS,
      1, 65536, 65536, 0, nullptr));
  if (result->channel.get() == INVALID_HANDLE_VALUE)
    throw std::system_error(GetLastError(), std::system_category(), "Create SMB1 pipe");

  // Connect both ends here. Only the already connected client end is inherited.
  SECURITY_ATTRIBUTES security{sizeof(SECURITY_ATTRIBUTES), nullptr, TRUE};
  OwnedHandle child(CreateFileW(name.c_str(), GENERIC_READ | GENERIC_WRITE, 0,
      &security, OPEN_EXISTING, FILE_FLAG_OVERLAPPED, nullptr));
  ULONG peer = 0;
  if (child.get() == INVALID_HANDLE_VALUE ||
      !GetNamedPipeClientProcessId(result->channel.get(), &peer) || peer != GetCurrentProcessId())
    throw std::runtime_error("Cannot connect private SMB1 pipe");
  OwnedHandle errors(CreateFileW(L"NUL", GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_WRITE,
      &security, OPEN_EXISTING, 0, nullptr));
  if (errors.get() == INVALID_HANDLE_VALUE) throw std::runtime_error("Cannot open worker error stream");

  SIZE_T size = 0;
  InitializeProcThreadAttributeList(nullptr, 1, 0, &size);
  std::vector<std::byte> buffer(size);
  auto *attributes = reinterpret_cast<LPPROC_THREAD_ATTRIBUTE_LIST>(buffer.data());
  if (!InitializeProcThreadAttributeList(attributes, 1, 0, &size))
    throw std::runtime_error("Cannot initialize worker handle list");
  std::unique_ptr<_PROC_THREAD_ATTRIBUTE_LIST, decltype(&DeleteProcThreadAttributeList)>
      cleanup(attributes, DeleteProcThreadAttributeList);
  HANDLE handles[]{child.get(), errors.get()};
  if (!UpdateProcThreadAttribute(attributes, 0, PROC_THREAD_ATTRIBUTE_HANDLE_LIST,
                                 handles, sizeof(handles), nullptr, nullptr))
    throw std::runtime_error("Cannot restrict inherited worker handles");
  STARTUPINFOEXW startup{};
  startup.lpAttributeList = attributes;
  startup.StartupInfo.cb = sizeof(startup);
  startup.StartupInfo.dwFlags = STARTF_USESTDHANDLES;
  startup.StartupInfo.hStdInput = startup.StartupInfo.hStdOutput = child.get();
  startup.StartupInfo.hStdError = errors.get();
  PROCESS_INFORMATION launched{};
  if (!CreateProcessW(worker.c_str(), nullptr, nullptr, nullptr, TRUE,
                      CREATE_NO_WINDOW | EXTENDED_STARTUPINFO_PRESENT,
                      nullptr, nullptr, &startup.StartupInfo, &launched))
    throw std::system_error(GetLastError(), std::system_category(), "Start SMB1 worker");
  CloseHandle(launched.hThread);
  result->process.reset(launched.hProcess);
  return result;
}

static cardio::promise<std::string> resolve_ipv4(
    std::string name, unsigned port, cardio::cancellation stop) {
  WinsockRuntime winsock;
  auto endpoints = std::move(co_await resolve_win32_endpoints(std::move(name), port, stop));
  for (auto *entry = endpoints.get(); entry; entry = entry->ai_next) {
    if (entry->ai_family != AF_INET) continue;
    char text[INET_ADDRSTRLEN]{};
    const auto *address = reinterpret_cast<const sockaddr_in *>(entry->ai_addr);
    if (inet_ntop(AF_INET, &address->sin_addr, text, sizeof(text))) co_return std::string(text);
  }
  throw std::invalid_argument("SMB1 requires an IPv4 address");
}

}
