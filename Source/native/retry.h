#pragma once
#include <ctime>
struct Retry {
  int failures = 0;
  time_t due = 0;
  int failed(time_t now) {
    static constexpr int delay[] = {10, 30, 120, 300, 600};
    if (failures < 5)
      ++failures;
    int seconds = delay[failures - 1];
    due = now + seconds;
    return seconds;
  }
  void reset() {
    failures = 0;
    due = 0;
  }
  bool ready(time_t now) const { return !due || now >= due; }
};
