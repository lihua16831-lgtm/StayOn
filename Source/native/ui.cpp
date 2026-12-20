#include "common.h"
#include "flutter_windows.h"
FlutterDesktopViewControllerRef view = nullptr;
HWND child = nullptr;
bool smoke = false, frameReady = false;
LRESULT CALLBACK app(HWND w, UINT msg, WPARAM wp, LPARAM lp) {
  LRESULT result = 0;
  if (view && FlutterDesktopViewControllerHandleTopLevelWindowProc(
                  view, w, msg, wp, lp, &result))
    return result;
  switch (msg) {
  case WM_GETMINMAXINFO: {
    auto m = (MINMAXINFO *)lp;
    UINT dpi = GetDpiForWindow(w);
    m->ptMinTrackSize = {MulDiv(680, dpi, 96), MulDiv(520, dpi, 96)};
    return 0;
  }
  case WM_SIZE:
    if (wp == SIZE_MINIMIZED && FindWindowW(guardClass, nullptr)) {
      PostMessageW(w, WM_CLOSE, 0, 0);
      return 0;
    }
    if (child)
      MoveWindow(child, 0, 0, LOWORD(lp), HIWORD(lp), TRUE);
    return 0;
  case WM_SETFOCUS:
    if (child)
      SetFocus(child);
    return 0;
  case WM_DPICHANGED: {
    auto b = (RECT *)lp;
    SetWindowPos(w, nullptr, b->left, b->top, b->right - b->left,
                 b->bottom - b->top, SWP_NOZORDER);
    return 0;
  }
  case WM_TIMER:
    if (smoke) {
      DestroyWindow(w);
      return 0;
    }
    break;
  case WM_DESTROY:
    PostQuitMessage(0);
    return 0;
  }
  return DefWindowProcW(w, msg, wp, lp);
}
int WINAPI wWinMain(HINSTANCE h, HINSTANCE, PWSTR args, int) {
  smoke = wcscmp(args, L"--smoke-test") == 0;
  HANDLE lock = CreateMutexW(nullptr, FALSE, L"Local\\StayOn.Settings.1");
  if (!lock || GetLastError() == ERROR_ALREADY_EXISTS) {
    auto w = FindWindowW(uiClass, nullptr);
    if (w) {
      ShowWindow(w, SW_RESTORE);
      SetForegroundWindow(w);
    }
    return smoke ? 3 : 0;
  }
  CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
  SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
  WNDCLASSW wc{};
  wc.lpfnWndProc = app;
  wc.lpszClassName = uiClass;
  wc.hInstance = h;
  wc.hIcon = LoadIconW(h, MAKEINTRESOURCEW(101));
  wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
  RegisterClassW(&wc);
  RECT b;
  SystemParametersInfoW(SPI_GETWORKAREA, 0, &b, 0);
  int dpi = GetDpiForSystem(),
      width = std::min<int>(b.right - b.left, MulDiv(920, dpi, 96)),
      height = std::min<int>(b.bottom - b.top, MulDiv(800, dpi, 96));
  HWND w = CreateWindowW(
      uiClass, L"StayOn", WS_OVERLAPPEDWINDOW | WS_CLIPCHILDREN,
      (b.left + b.right - width) / 2, (b.top + b.bottom - height) / 2, width,
      height, nullptr, nullptr, h, nullptr);
  RECT r{};
  GetClientRect(w, &r);
  W path = dir() + L"data\\", assets = path + L"flutter_assets",
    icu = path + L"icudtl.dat", aot = path + L"app.so";
  FlutterDesktopEngineProperties p{};
  p.impeller_switch = DisabledImpeller;
  p.assets_path = assets.c_str();
  p.icu_data_path = icu.c_str();
  p.aot_library_path = aot.c_str();
  auto engine = FlutterDesktopEngineCreate(&p);
  if (engine)
    view = FlutterDesktopViewControllerCreate(r.right, r.bottom, engine);
  if (!view) {
    if (smoke)
      return 1;
    MessageBoxW(nullptr, L"Flutter 启动失败，请检查安装目录中的 data 文件。",
                L"StayOn", MB_ICONERROR);
    return 1;
  }
  child = FlutterDesktopViewGetHWND(FlutterDesktopViewControllerGetView(view));
  SetParent(child, w);
  MoveWindow(child, 0, 0, r.right, r.bottom, TRUE);
  if (smoke) {
    SetTimer(w, 1, 30000, nullptr);
    FlutterDesktopEngineSetNextFrameCallback(
        engine,
        [](void *ptr) {
          frameReady = true;
          SetTimer((HWND)ptr, 1, 5000, nullptr);
        },
        w);
  }
  ShowWindow(w, SW_SHOW);
  SetFocus(child);
  FlutterDesktopViewControllerForceRedraw(view);
  MSG m;
  while (GetMessageW(&m, nullptr, 0, 0) > 0) {
    TranslateMessage(&m);
    DispatchMessageW(&m);
  }
  FlutterDesktopViewControllerDestroy(view);
  CoUninitialize();
  CloseHandle(lock);
  return smoke && !frameReady ? 2 : 0;
}
