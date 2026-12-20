#pragma once
#include "common.h"
#include <cstdio>
#include <sddl.h>
#include <sstream>
#include <objbase.h>
#include <oleauto.h>
#include <taskschd.h>
inline W root() {
  wchar_t b[MAX_PATH]{};
  SHGetFolderPathW(nullptr, CSIDL_LOCAL_APPDATA, nullptr, 0, b);
  W path = W(b) + L"\\StayOnData\\";
  CreateDirectoryW(path.c_str(), nullptr);
  return path;
}
inline S readData(W name) {
  HANDLE f = CreateFileW((root() + name).c_str(), GENERIC_READ,
                         FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE,
                         nullptr, OPEN_EXISTING, 0, nullptr);
  if (f == INVALID_HANDLE_VALUE)
    return {};
  DWORD sz = std::min<DWORD>(GetFileSize(f, nullptr), 512 * 1024), got = 0;
  S r(sz, 0);
  ReadFile(f, r.data(), sz, &got, nullptr);
  CloseHandle(f);
  r.resize(got);
  return r;
}
inline bool store(W name, const S &data) {
  W path = root() + name,
    temp = path + to_wstring(GetCurrentProcessId()) + L".tmp";
  HANDLE f = CreateFileW(temp.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS,
                         FILE_ATTRIBUTE_NORMAL, nullptr);
  if (f == INVALID_HANDLE_VALUE)
    return false;
  DWORD count = 0;
  BOOL ok = WriteFile(f, data.data(), data.size(), &count, nullptr);
  CloseHandle(f);
  if (ok && count == data.size() &&
      MoveFileExW(temp.c_str(), path.c_str(), MOVEFILE_REPLACE_EXISTING))
    return true;
  DeleteFileW(temp.c_str());
  return false;
}
struct Config {
  W exe, profile;
  int minutes = 10;
  bool awake = true;
  W backup;
  bool autoWifi = false;
  bool valid() const {
    return !exe.empty() && !profile.empty() && minutes > 0 && minutes <= 1440;
  }
  S pack() const {
    return u8(exe) + "\n" + u8(profile) + "\n" + std::to_string(minutes) +
           "\n" + (awake ? "1" : "0") + "\n" + u8(backup) +
           "\n" + (autoWifi ? "1" : "0");
  }
  static Config load() {
    std::istringstream lines(readData(L"settings.txt"));
    S e, p;
    std::getline(lines, e);
    std::getline(lines, p);
    Config c;
    c.exe = wide(e);
    c.profile = wide(p);
    lines >> c.minutes >> c.awake;
    lines.ignore(2, '\n');
    S extra;
    std::getline(lines, extra);
    c.backup = wide(extra);
    c.autoWifi = std::getline(lines, extra) && extra == "1";
    return c;
  }
};
inline W sid() {
  HANDLE token = nullptr;
  if (!OpenProcessToken(GetCurrentProcess(), TOKEN_QUERY, &token))
    return {};
  DWORD len = 0;
  GetTokenInformation(token, TokenUser, nullptr, 0, &len);
  std::vector<BYTE> b(len);
  LPWSTR s = nullptr;
  W a;
  if (GetTokenInformation(token, TokenUser, b.data(), len, &len) &&
      ConvertSidToStringSidW(((TOKEN_USER *)b.data())->User.Sid, &s)) {
    a = s;
    LocalFree(s);
  }
  CloseHandle(token);
  return a;
}
inline int taskState(const W &name) {
  if (FAILED(CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED)))
    return -1;
  ITaskService *service = nullptr;
  ITaskFolder *folder = nullptr;
  IRegisteredTask *task = nullptr;
  VARIANT empty{};
  VARIANT_BOOL enabled = VARIANT_FALSE;
  BSTR rootName = SysAllocString(L"\\"),
       taskName = SysAllocString(name.c_str());
  HRESULT hr =
      CoCreateInstance(CLSID_TaskScheduler, nullptr, CLSCTX_INPROC_SERVER,
                       IID_ITaskService, (void **)&service);
  if (SUCCEEDED(hr))
    hr = service->Connect(empty, empty, empty, empty);
  if (SUCCEEDED(hr))
    hr = service->GetFolder(rootName, &folder);
  if (SUCCEEDED(hr))
    hr = folder->GetTask(taskName, &task);
  int result = -1;
  if (hr == HRESULT_FROM_WIN32(ERROR_FILE_NOT_FOUND) ||
      hr == HRESULT_FROM_WIN32(ERROR_PATH_NOT_FOUND))
    result = 0;
  if (SUCCEEDED(hr) && task && SUCCEEDED(task->get_Enabled(&enabled)))
    result = enabled ? 2 : 1;
  if (task)
    task->Release();
  if (folder)
    folder->Release();
  if (service)
    service->Release();
  SysFreeString(rootName);
  SysFreeString(taskName);
  CoUninitialize();
  return result;
}
inline bool scheduler(const W &mode) {
  W user = sid();
  if (user.empty())
    return false;
  if (mode == L"query" || mode == L"exists") {
    int state = taskState(L"StayOn-" + user);
    return mode == L"exists" ? state > 0 : state == 2;
  }
  W args = L" /TN StayOn-" + user;
  W xmlfile = root() + L"task.xml";
  if (mode == L"on") {
    W exe = dir() + L"Recovery.exe";
    for (size_t i = 0; (i = exe.find(L'&', i)) != W::npos; i += 5)
      exe.replace(i, 1, L"&amp;");
    W xml = L"\uFEFF<?xml version=\"1.0\" encoding=\"UTF-16\"?>"
            L"<Task version=\"1.2\" "
            L"xmlns=\"http://schemas.microsoft.com/windows/2004/02/mit/task\">"
            L"<Triggers><LogonTrigger><Enabled>true</Enabled><UserId>" +
            user +
            L"</UserId></LogonTrigger></Triggers>"
            L"<Principals><Principal id=\"Owner\"><UserId>" +
            user +
            L"</UserId><LogonType>InteractiveToken</LogonType>"
            L"<RunLevel>LeastPrivilege</RunLevel></Principal></Principals>"
            L"<Settings><MultipleInstancesPolicy>IgnoreNew</"
            L"MultipleInstancesPolicy><DisallowStartIfOnBatteries>false</"
            L"DisallowStartIfOnBatteries>"
            L"<StopIfGoingOnBatteries>false</"
            L"StopIfGoingOnBatteries><RunOnlyIfNetworkAvailable>false</"
            L"RunOnlyIfNetworkAvailable>"
            L"<ExecutionTimeLimit>PT0S</"
            L"ExecutionTimeLimit><RestartOnFailure><Interval>PT1M</"
            L"Interval><Count>3</Count></RestartOnFailure></Settings>"
            L"<Actions Context=\"Owner\"><Exec><Command>" +
            exe + L"</Command></Exec></Actions></Task>";
    if (!store(L"task.xml", S((char *)xml.data(), xml.size() * 2)))
      return false;
    args = L"/Create" + args + L" /XML \"" + xmlfile + L"\" /F";
  } else if (mode == L"off")
    args = L"/Delete" + args + L" /F";
  else if (mode == L"run")
    args = L"/Run" + args;
  else
    args = L"/Query" + args;
  wchar_t sys[MAX_PATH];
  GetSystemDirectoryW(sys, MAX_PATH);
  W tool = W(sys) + L"\\schtasks.exe", line = L"\"" + tool + L"\" " + args;
  STARTUPINFOW si{sizeof(si)};
  PROCESS_INFORMATION pi{};
  if (!CreateProcessW(tool.c_str(), line.data(), nullptr, nullptr, FALSE,
                      CREATE_NO_WINDOW, nullptr, nullptr, &si, &pi))
    return false;
  DWORD code = 1;
  if (WaitForSingleObject(pi.hProcess, 12000) == WAIT_OBJECT_0)
    GetExitCodeProcess(pi.hProcess, &code);
  CloseHandle(pi.hThread);
  CloseHandle(pi.hProcess);
  if (mode == L"on")
    DeleteFileW(xmlfile.c_str());
  return code == 0 && (mode != L"on" || taskState(L"StayOn-" + user) == 2);
}

inline bool setAutostart(bool enable) {
  auto user = sid();
  if (user.empty())
    return false;
  W name = L"StayOn-" + user;
  int state = taskState(name);
  if (state < 0)
    return false;
  if (enable)
    return scheduler(L"on");
  return state == 0 || (scheduler(L"off") && taskState(name) == 0);
}
