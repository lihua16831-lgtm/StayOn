#pragma once
#define NOMINMAX
#define WIN32_LEAN_AND_MEAN
#include <windows.h>

#include <algorithm>
#include <cstdio>
#include <shellapi.h>
#include <shlobj.h>
#include <string>
#include <vector>
using W = std::wstring;
using S = std::string;
using std::to_wstring;
inline W dir() {
  wchar_t b[32768];
  GetModuleFileNameW(nullptr, b, 32768);
  W s = b;
  return s.substr(0, s.rfind(L'\\') + 1);
}
inline S u8(const W &s) {
  int n = WideCharToMultiByte(CP_UTF8, 0, s.data(), s.size(), nullptr, 0,
                              nullptr, nullptr);
  S r(n, 0);
  if (n)
    WideCharToMultiByte(CP_UTF8, 0, s.data(), s.size(), r.data(), n, nullptr,
                        nullptr);
  return r;
}
inline W wide(const S &s, UINT cp = CP_UTF8) {
  int n = MultiByteToWideChar(cp, MB_ERR_INVALID_CHARS, s.data(), s.size(),
                              nullptr, 0);
  W r(n, 0);
  if (n)
    MultiByteToWideChar(cp, MB_ERR_INVALID_CHARS, s.data(), s.size(), r.data(),
                        n);
  return r;
}
inline S q(const W &s) {
  S a = "\"";
  for (unsigned char c : u8(s)) {
    if (c == '"' || c == '\\')
      a += '\\';
    if (c < 32) {
      char buf[10];
      sprintf(buf, "\\u%04x", c);
      a += buf;
    } else
      a += char(c);
  }
  return a + "\"";
}
inline const wchar_t *guardClass = L"StayOn.Agent.v1",
                     *uiClass = L"StayOn.Settings.v1";
inline bool launch(const W &path) {
  STARTUPINFOW si{sizeof(si)};
  PROCESS_INFORMATION pi{};
  W line = L"\"" + path + L"\"", wd = path.substr(0, path.rfind(L'\\'));
  if (!CreateProcessW(path.c_str(), line.data(), nullptr, nullptr, FALSE, 0,
                      nullptr, wd.c_str(), &si, &pi))
    return false;
  CloseHandle(pi.hThread);
  CloseHandle(pi.hProcess);
  return true;
}
