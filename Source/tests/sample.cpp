// Stand-in test process used instead of the user's remote control client.
#include <windows.h>
int WINAPI wWinMain(HINSTANCE, HINSTANCE, PWSTR, int) {
#ifdef STAYON_LONG_TEST
  Sleep(95000);
#else
  Sleep(24000);
#endif
  return 0;
}
