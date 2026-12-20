// The supervisor sleeps on a kernel handle; no UI, hooks or polling.
#include "supervision.h"
// If Task Scheduler restarted only Recovery, adopt the surviving guard.
HANDLE existingGuard(const W &exe) {
  HWND window = FindWindowW(guardClass, nullptr);
  DWORD pid = 0;
  if (!window || !GetWindowThreadProcessId(window, &pid))
    return nullptr;
  HANDLE process = OpenProcess(SYNCHRONIZE | PROCESS_QUERY_LIMITED_INFORMATION,
                               FALSE, pid);
  if (!process)
    return nullptr;
  wchar_t path[32768];
  DWORD length = 32768;
  if (QueryFullProcessImageNameW(process, 0, path, &length) &&
      !_wcsicmp(path, exe.c_str()))
    return process;
  CloseHandle(process);
  return nullptr;
}
int WINAPI wWinMain(HINSTANCE, HINSTANCE, PWSTR args, int) {
  bool adoptOnly = W(args) == L"adopt";
  HANDLE lock = CreateMutexW(nullptr, FALSE, L"Local\\StayOn.Recovery.1");
  if (!lock || GetLastError() == ERROR_ALREADY_EXISTS)
    return 0;
  HANDLE stop = CreateEventW(nullptr, TRUE, FALSE, L"Local\\StayOn.Stop.1");
  W exe = dir() + L"Guard.exe";
  int failures = 0;
  while (stop && WaitForSingleObject(stop, 0) == WAIT_TIMEOUT) {
    W cmd = L"\"" + exe + L"\"" + (failures ? L" recovered" : L"");
    STARTUPINFOW si{sizeof(si)};
    PROCESS_INFORMATION pi{};
    ULONGLONG begin = GetTickCount64();
    DWORD code = 1;
    pi.hProcess = existingGuard(exe);
    if (adoptOnly && !pi.hProcess)
      return 0;
    adoptOnly = false;
    if (pi.hProcess || CreateProcessW(exe.c_str(), cmd.data(), nullptr, nullptr, FALSE, 0,
                       nullptr, dir().c_str(), &si, &pi)) {
      if (pi.hThread)
        CloseHandle(pi.hThread);
      // Wait briefly for initial window creation, then sleep on the handle.
      for (int i = 0; i < 100; ++i) {
        HWND hwnd = FindWindowW(guardClass, nullptr);
        DWORD pid = 0;
        if (hwnd && GetWindowThreadProcessId(hwnd, &pid) &&
            pid == GetProcessId(pi.hProcess)) {
          PostMessageW(hwnd, SUPERVISOR_READY, GetCurrentProcessId(), 0);
          break;
        }
        if (WaitForSingleObject(pi.hProcess, 50) != WAIT_TIMEOUT)
          break;
      }
      WaitForSingleObject(pi.hProcess, INFINITE);
      GetExitCodeProcess(pi.hProcess, &code);
      CloseHandle(pi.hProcess);
      if (code == 0)
        return 0;
    }
    if (GetTickCount64() - begin > 300000)
      failures = 0;
    if (++failures > 3)
      return 0;
    if (WaitForSingleObject(stop, failures == 1   ? 10000
                                  : failures == 2 ? 30000
                                                  : 60000) != WAIT_TIMEOUT)
      break;
  }
  return 0;
}
