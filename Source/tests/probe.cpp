// Read-only checks for an already running UU client and connected adapter.
#include "../native/guard.cpp"
#include <cassert>
int wmain(int argc, wchar_t **argv) {
  if (argc != 2) return 2;
  auto target = residentPath(argv[1]);
  assert(exists(target));
  DWORD pid = 0;
  assert(running(target, &pid) == 1);
  HANDLE proc = OpenProcess(SYNCHRONIZE, FALSE, pid);
  assert(proc && WaitForSingleObject(proc, 0) == WAIT_TIMEOUT);
  CloseHandle(proc);
  puts("UU resident path, session and SYNCHRONIZE verified");
  Wifi net;
  net.read(false);
  assert(net.error.empty());
  W current;
  for (auto &n : net.list)
    if (n.connected && !n.profile.empty()) current = n.profile;
  assert(!current.empty());
  HANDLE cancel = CreateEventW(nullptr, TRUE, TRUE, nullptr);
  assert(cancel);
  auto primary = recoverWifi(net, current, {}, false, cancel);
  assert(primary.ok && !primary.attempted && !primary.backup);
  auto backup = recoverWifi(net, L"__StayOn_Missing_QA__", current, true, cancel);
  assert(backup.ok && backup.backup && !backup.attempted);
  CloseHandle(cancel);
  puts("Current primary and retained backup verified, no WlanConnect");
  return 0;
}
