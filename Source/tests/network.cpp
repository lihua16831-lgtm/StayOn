#include "../native/restore.h"
#include <cassert>

struct Fake {
  W active, error, calls, available;
  bool attempted = false;
  int full = 0, powers = 0;
  void prepareRadio(HANDLE) { ++powers; }
  void read(bool, bool currentOnly = false) { if (!currentOnly) ++full; }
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
  assert(run(f).ok && f.calls.empty() && f.full == 0);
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
  assert(!run(f).ok && f.calls == L"P");
  CloseHandle(cancel);
}
