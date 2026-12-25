#include "../native/restore.h"
#include <cassert>

struct Fake {
  W active, error, calls, available;
  bool attempted = false;
  W discovered, scanError, joined;
  bool cancelScan = false;
  int full = 0, powers = 0, scans = 0;
  void prepareRadio(HANDLE) { ++powers; }
  void read(bool currentOnly = false) { if (!currentOnly) ++full; }
  W refresh(HANDLE cancel) {
    ++scans;
    if (cancelScan) SetEvent(cancel);
    if (!joined.empty()) active = joined;
    if (!discovered.empty()) available = discovered;
    read();
    return scanError;
  }
  W connectedName(const W &p) { return p; }
  bool ok(const W &p) { return p == active; }
  W restore(const W &p, HANDLE) {
    calls += p;
    if (available.find(p) == W::npos)
      return L"absent";
    attempted = true;
    active = p;
    return L"connected";
  }
};
int main() {
  HANDLE cancel = CreateEventW(nullptr, TRUE, FALSE, nullptr);
  auto run = [&](Fake &f, bool keep = false) {
    return recoverWifi(f, L"P", L"B", keep, cancel);
  };
  Fake f;
  f.active = L"P";
  assert(run(f).ok && f.calls.empty() && f.full == 0 && f.scans == 0);
  f = {};
  f.active = f.available = L"B"; // Windows cache contains only the backup
  f.discovered = L"PB";         // the primary reappears between checks
  assert(run(f,true).backup && f.scans == 0 && f.calls.empty());
  auto switched = run(f);
  assert(switched.ok && !switched.backup && f.active == L"P");
  assert(f.scans == 1 && f.calls == L"P");
  f = {};
  f.active = L"B";
  f.available = L"PB";
  f.discovered = L"B"; // stale positive must not cause a handoff
  assert(run(f).backup && f.scans == 1 && !f.attempted && f.active == L"B");
  f = {};
  f.active = L"B";
  f.available = L"PB";
  f.scanError = L"timeout";
  auto retained = run(f);
  assert(retained.ok && retained.backup && f.calls.empty());
  assert(retained.message.find(L"timeout") != W::npos);
  f.active.clear();
  assert(run(f).ok && f.calls == L"P"); // offline cache fallback
  f = {};
  f.joined = L"P";
  assert(run(f).ok && f.calls.empty());
  f = {};
  f.cancelScan = true;
  f.discovered = L"PB";
  assert(!run(f).ok && f.scans == 1 && f.calls.empty());
  ResetEvent(cancel);
  f = {};
  f.active = L"wrong";
  f.available = L"B";
  auto result = run(f);
  assert(result.ok && result.backup && f.calls == L"PB" && f.active == L"B");
  f.calls.clear();
  f.available = L"PB";
  assert(run(f,true).backup && f.calls.empty());
  assert(!run(f).backup && f.active == L"P" && f.calls == L"P");
  f = {};
  f.error = L"denied";
  assert(!run(f).ok && f.calls.empty());
  f = {};
  f.active = L"wrong";
  assert(!run(f).ok && f.active == L"wrong" && f.calls == L"PB");
  f = {};
  f.available = L"P";
  assert(run(f).ok && f.calls == L"P");
  f = {};
  assert(!f.powers);
  f = {};
  f.available = L"B";
  assert(recoverWifi(f,L"P",L"B",false,cancel,true).backup && f.powers==1);
  assert(recoverWifi(f,L"P",L"B",true,cancel,true).backup && f.powers==1);
  f = {};
  SetEvent(cancel);
  assert(!recoverWifi(f,L"P",L"B",true,cancel,true).ok && !f.powers);
  f = {};
  assert(!run(f).ok && f.calls.empty() && f.scans == 0);
  CloseHandle(cancel);
}
