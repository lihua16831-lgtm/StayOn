#pragma once
#include "common.h"

// Task Scheduler may record a nonzero code without retrying. Only supervise
// the matching instance while our tray window is alive, never after Quit.
constexpr UINT SUPERVISOR_READY = WM_APP + 9, SUPERVISOR_EXIT = WM_APP + 10;
constexpr UINT_PTR SUPERVISOR_TIMER = 3;
struct Supervisor {
  HANDLE process = nullptr, wait = nullptr;
  ULONGLONG since = 0;
  unsigned failures = 0;
  static void WINAPI exited(PVOID ctx, BOOLEAN) {
    PostMessageW((HWND)ctx, SUPERVISOR_EXIT, 0, 0);
  }
  void clear(HWND hwnd) {
    KillTimer(hwnd, SUPERVISOR_TIMER);
    if (wait)
      UnregisterWaitEx(wait, INVALID_HANDLE_VALUE);
    if (process)
      CloseHandle(process);
    process = wait = nullptr;
  }
  bool attach(HWND hwnd, DWORD pid) {
    HANDLE h = OpenProcess(SYNCHRONIZE | PROCESS_QUERY_LIMITED_INFORMATION,
                           FALSE, pid);
    if (!h)
      return false;
    wchar_t path[32768];
    DWORD size = 32768, other, own;
    if (!ProcessIdToSessionId(pid, &other) ||
        !ProcessIdToSessionId(GetCurrentProcessId(), &own) || own != other ||
        !QueryFullProcessImageNameW(h, 0, path, &size) ||
        _wcsicmp(path, (dir() + L"Recovery.exe").c_str())) {
      CloseHandle(h);
      return false;
    }
    clear(hwnd);
    process = h;
    since = GetTickCount64();
    if (RegisterWaitForSingleObject(&wait, process, exited, hwnd, INFINITE,
                                    WT_EXECUTEONLYONCE))
      return true;
    clear(hwnd);
    return false;
  }
  W retry(HWND hwnd) {
    static constexpr unsigned seconds[] = {10,30,60};
    if (failures >= 3)
      return L"恢复进程连续异常，已停止重试";
    unsigned delay = seconds[failures++];
    SetTimer(hwnd, SUPERVISOR_TIMER, delay * 1000, nullptr);
    return L"恢复进程异常退出 · " + to_wstring(delay) + L" 秒后重试";
  }
  W lost(HWND hwnd) {
    if (!process || WaitForSingleObject(process, 0) != WAIT_OBJECT_0)
      return {};
    DWORD code = 0;
    GetExitCodeProcess(process, &code);
    clear(hwnd);
    if (!code)
      return {};
    if (GetTickCount64() - since > 300000)
      failures = 0;
    return retry(hwnd);
  }
  W restart(HWND hwnd) {
    KillTimer(hwnd, SUPERVISOR_TIMER);
    if (process)
      return {};
    W exe = dir() + L"Recovery.exe";
    W cmd = L"\"" + exe + L"\" adopt";
    STARTUPINFOW si{sizeof(si)};
    PROCESS_INFORMATION pi{};
    if (!CreateProcessW(exe.c_str(), cmd.data(), nullptr, nullptr, FALSE, 0,
                        nullptr, dir().c_str(), &si, &pi))
      return retry(hwnd);
    CloseHandle(pi.hThread);
    CloseHandle(pi.hProcess);
    return L"已请求恢复进程重新接管";
  }
};
