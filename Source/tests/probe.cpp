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
  net.read();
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
  // Exercise the real driver and the handoff decision without WlanConnect.
  struct ScanOnly : Wifi {
    W restore(const W &, HANDLE) { return L"probe only"; }
  } probe;
  ResetEvent(cancel);
  auto begin = GetTickCount64();
  auto checked = recoverWifi(probe, L"__StayOn_Missing_QA__", current, false, cancel);
  assert(checked.ok && checked.backup && !checked.attempted);
  if (probe.scanNote != L"已主动扫描") {
    fprintf(stderr, "Scan: %s\n", u8(probe.scanNote).c_str());
    return 3;
  }
  assert(probe.scanNote == L"已主动扫描" && probe.ok(current));
  printf("Active scan completed in %llu ms, existing association retained\n",
         GetTickCount64()-begin);
  CloseHandle(cancel);
  puts("Current primary and retained backup verified, no WlanConnect");
  return 0;
}
