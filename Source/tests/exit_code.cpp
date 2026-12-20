// Install in a scratch directory as Guard.exe next to a copy of Recovery.exe.
// Exit with an error once, then exit normally. Only writes inside the test
// folder.
#include "../native/common.h"
int WINAPI wWinMain(HINSTANCE, HINSTANCE, PWSTR args, int) {
  const bool again = W(args) == L"recovered";
  auto path = dir() + (again ? L"restarted.ok" : L"started.ok");
  auto f = CreateFileW(path.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS,
                       0, nullptr);
  if (f != INVALID_HANDLE_VALUE)
    CloseHandle(f);
  return again ? 0 : 9;
}
