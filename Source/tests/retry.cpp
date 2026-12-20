#include "../native/retry.h"
#include <cassert>
int main() {
  Retry uu, wifi;
  assert(uu.ready(0) && wifi.ready(0));
  int t = 100, expected[] = {10, 30, 120, 300, 600, 600};
  for (int s : expected) {
    assert(uu.failed(t) == s);
    assert(!uu.ready(t + s - 1) && uu.ready(t + s));
    assert(wifi.ready(t));
    t += s;
  }
  uu.reset();
  assert(uu.ready(0) && uu.failed(t) == 10);
}
