#include "network.h"
#include "retry.h"
#include "supervision.h"
Supervisor supervisor;
#include "storage.h"
#include <commdlg.h>
#include <cstdio>
#include <ctime>
#include <thread>
#include <tlhelp32.h>
constexpr UINT TRAY = WM_APP + 1, RELOAD = WM_APP + 2, CHECK = WM_APP + 3,
               PAUSE = WM_APP + 4, QUIT = WM_APP + 5, DONE = WM_APP + 6;
HWND window;
HANDLE cancelEvent;
Config cfg;
struct Job {
  UINT id;
  Retry retry;
  time_t due = 0;
  bool busy = false, followup = false, obsolete = false;
  W reason;
  std::thread worker;
};
Job appJob{1}, netJob{2};
bool busyNow() { return appJob.busy || netJob.busy; }
bool paused = false, awake = false, pending = false;
time_t last = 0, keepBackupUntil = 0, launchedAt = 0;
W uu = L"等待检查", wifi = L"等待检查", active;
NOTIFYICONDATAW tray{};
constexpr UINT NET_DOWN = WM_APP + 7, UU_EXIT = WM_APP + 8, RADIO_OFF = WM_APP + 11;
HANDLE watched = nullptr, waitToken = nullptr, radio = nullptr;
struct ProcessResult {
  W message;
  HANDLE handle = nullptr;
  bool attempted = false;
};
ProcessResult processResult;
WifiResult wifiResult;

void logLine(W msg);
void WINAPI appExited(PVOID ctx, BOOLEAN) {
  PostMessageW((HWND)ctx, UU_EXIT, 0, 0);
}
void WINAPI wifiEvent(PWLAN_NOTIFICATION_DATA data, PVOID ctx) {
  if (data && data->NotificationSource == WLAN_NOTIFICATION_SOURCE_MSM &&
      data->NotificationCode == wlan_notification_msm_radio_state_change &&
      data->pData && data->dwDataSize >= sizeof(WLAN_PHY_RADIO_STATE) &&
      static_cast<WLAN_PHY_RADIO_STATE *>(data->pData)->dot11SoftwareRadioState ==
          dot11_radio_state_off)
    PostMessageW((HWND)ctx, RADIO_OFF, 0, 0);
  if (data && data->NotificationSource == WLAN_NOTIFICATION_SOURCE_ACM &&
      data->NotificationCode == wlan_notification_acm_disconnected)
    PostMessageW((HWND)ctx, NET_DOWN, 0, 0);
}
void listenWifi() {
  if (radio)
    return;
  DWORD v = 0;
  DWORD e = WlanOpenHandle(2, nullptr, &v, &radio);
  if (!e && cfg.autoWifi)
    e = WlanRegisterNotification(radio, WLAN_NOTIFICATION_SOURCE_ACM |
                                 WLAN_NOTIFICATION_SOURCE_MSM, FALSE,
                                 wifiEvent, window, nullptr, nullptr);
  if (radio && (!cfg.autoWifi || e))
    e = WlanRegisterNotification(radio, WLAN_NOTIFICATION_SOURCE_ACM, FALSE,
                                 wifiEvent, window, nullptr, nullptr);
  if (e) {
    if (radio)
      WlanCloseHandle(radio, nullptr);
    radio = nullptr;
    logLine(L"Wi-Fi 监听不可用，保留定时检查 · " + to_wstring(e));
  }
}
void unwatch() {
  if (waitToken) {
    UnregisterWaitEx(waitToken, INVALID_HANDLE_VALUE);
    waitToken = nullptr;
  }
  if (watched) {
    CloseHandle(watched);
    watched = nullptr;
  }
}
bool exists(const W &p) {
  DWORD a = GetFileAttributesW(p.c_str());
  return a != INVALID_FILE_ATTRIBUTES && !(a & FILE_ATTRIBUTE_DIRECTORY);
}
int running(const W &path, DWORD *found = nullptr) {
  W name = path.substr(path.rfind(L'\\') + 1);
  HANDLE list = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
  if (list == INVALID_HANDLE_VALUE)
    return -1;
  PROCESSENTRY32W x{};
  x.dwSize = sizeof(x);
  int result = 0;
  DWORD session = 0;
  ProcessIdToSessionId(GetCurrentProcessId(), &session);
  for (BOOL ok = Process32FirstW(list, &x); ok; ok = Process32NextW(list, &x)) {
    DWORD other = 0;
    if (_wcsicmp(x.szExeFile, name.c_str()) ||
        !ProcessIdToSessionId(x.th32ProcessID, &other) || session != other)
      continue;
    HANDLE proc =
        OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, x.th32ProcessID);
    if (!proc) {
      result = -1;
      continue;
    }
    wchar_t full[32768];
    DWORD n = 32768;
    if (!QueryFullProcessImageNameW(proc, 0, full, &n))
      result = -1;
    else if (!_wcsicmp(full, path.c_str()))
      result = 1;
    CloseHandle(proc);
    if (result == 1) {
      if (found)
        *found = x.th32ProcessID;
      break;
    }
  }
  CloseHandle(list);
  return result;
}
W residentPath(const W &exe) {
  auto slash = exe.rfind(L'\\');
  if (_wcsicmp(exe.substr(slash + 1).c_str(), L"GameViewer.exe") == 0) {
    W child = exe.substr(0, slash + 1) + L"bin\\GameViewer.exe";
    if (exists(child))
      return child;
  }
  return exe;
}
ProcessResult ensureUU(const W &path, bool attempted = false) {
  W target = residentPath(path);
  DWORD pid = 0;
  int live = running(target, &pid);
  if (live == 1) {
    HANDLE handle = OpenProcess(SYNCHRONIZE | PROCESS_QUERY_LIMITED_INFORMATION,
                                FALSE, pid);
    if (!handle)
      return {L"无法监听进程 · " + to_wstring(GetLastError()), nullptr, attempted};
    return {attempted ? L"已启动 · 进程运行中" : L"进程运行中", handle, attempted};
  }
  if (live < 0)
    return {L"无法确认进程权限", nullptr, attempted};
  if (attempted)
    return {L"未检测到常驻进程，请检查路径", nullptr, true};
  if (!exists(path))
    return {L"路径失效，请重新选择"};
  if (WaitForSingleObject(cancelEvent, 0) != WAIT_TIMEOUT)
    return {L"已暂停"};
  if (!launch(path))
    return {L"启动失败 · " + to_wstring(GetLastError()), nullptr, true};
  if (WaitForSingleObject(cancelEvent, 3500) != WAIT_TIMEOUT)
    return {L"已暂停"};
  return ensureUU(path, true);
}

void logLine(W msg) {
  SYSTEMTIME t;
  GetLocalTime(&t);
  wchar_t date[60];
  swprintf(date, 60, L"%02u-%02u  %02u:%02u:%02u   ", t.wMonth, t.wDay, t.wHour,
           t.wMinute, t.wSecond);
  S line = u8(W(date) + msg + L"\r\n");
  HANDLE file = CreateFileW((root() + L"events.log").c_str(), FILE_APPEND_DATA,
      FILE_SHARE_READ | FILE_SHARE_DELETE, nullptr, OPEN_ALWAYS, 0, nullptr);
  if (file == INVALID_HANDLE_VALUE)
    return;
  if (GetFileSize(file, nullptr) + line.size() <= 128 * 1024) {
    DWORD n;
    WriteFile(file, line.data(), static_cast<DWORD>(line.size()), &n, nullptr);
    CloseHandle(file);
    return;
  }
  CloseHandle(file);
  S data = readData(L"events.log");
  data += line;
  if (data.size() > 128 * 1024)
    data.erase(0, data.find('\n', 32768) + 1);
  store(L"events.log", data);
}
S flag(bool b) { return b ? "true" : "false"; }
void status() {
  auto nextRun = appJob.due && netJob.due ? std::min(appJob.due, netJob.due)
                                          : std::max(appJob.due, netJob.due);
  store(L"status.json",
        "{\"paused\":" + flag(paused) + ",\"busy\":" + flag(busyNow()) +
            ",\"awake\":" + flag(awake) + ",\"autoWifi\":" + flag(cfg.autoWifi) +
            ",\"last\":" + std::to_string(last) +
            ",\"next\":" + std::to_string(nextRun) + ",\"uu\":" + q(uu) +
            ",\"wifi\":" + q(wifi) + ",\"active\":" + q(active) + "}");
}
void power() {
  awake = cfg.awake && !paused;
  if (!SetThreadExecutionState(ES_CONTINUOUS |
                               (awake ? ES_SYSTEM_REQUIRED : 0))) {
    awake = false;
    logLine(L"无法更改防睡眠状态");
  }
}
void schedule(Job &job, time_t due, const W &why) {
  job.due = due;
  job.reason = why;
  auto ms = std::max<time_t>(1, due - time(nullptr)) * 1000;
  SetTimer(window, job.id, static_cast<UINT>(ms), nullptr);
}
void startJob(Job &job, const W &reason, bool manual = false) {
  if (paused || job.busy || pending)
    return;
  KillTimer(window, job.id);
  job.due = 0;
  job.busy = true;
  job.reason = reason;
  if (cfg.awake && !awake)
    power();
  if (&job == &appJob) {
    // The held process handle identifies the original instance even if a PID
    // is reused. Avoid a process snapshot when the same client is alive.
    if (watched && WaitForSingleObject(watched, 0) == WAIT_TIMEOUT) {
      processResult = {L"进程运行中", nullptr, false};
      PostMessageW(window, DONE, 1, 0);
    } else {
      unwatch();
      job.worker = std::thread([exe = cfg.exe] {
        processResult = ensureUU(exe);
        PostMessageW(window, DONE, 1, 0);
      });
    }
  } else {
    listenWifi();
    const bool keep = !manual && time(nullptr) < keepBackupUntil;
    job.worker = std::thread([settings = cfg, keep] {
      Wifi net;
      wifiResult = recoverWifi(net, settings.profile, settings.backup, keep,
                               cancelEvent, settings.autoWifi);
      wifiResult.poweredOn = net.poweredOn;
      wifiResult.scanNote = net.scanNote;
      PostMessageW(window, DONE, 2, 0);
    });
  }
}
void startBoth(const W &why) {
  ResetEvent(cancelEvent);
  startJob(appJob, why, true);
  startJob(netJob, why, true);
  status();
}
void reconfigure() {
  SetEvent(cancelEvent);
  unwatch();
  launchedAt = keepBackupUntil = 0;
  for (auto job : {&appJob, &netJob}) {
    KillTimer(window, job->id);
    job->obsolete = job->busy;
    job->followup = false;
    job->due = 0;
    job->retry.reset();
  }
  pending = !paused && busyNow();
  power();
  if (!paused && !pending)
    startBoth(L"更新设置 / 恢复守护");
  else
    status();
}
void finishJob(Job &job) {
  if (!job.busy)
    return;
  if (job.worker.joinable())
    job.worker.join();
  job.busy = false;
  bool app = &job == &appJob;
  if (job.obsolete || paused) {
    if (app && processResult.handle)
      CloseHandle(processResult.handle);
    job.obsolete = false;
    if (pending && !busyNow()) {
      pending = false;
      startBoth(L"更新设置 / 恢复守护");
    } else
      status();
    return;
  }
  last = time(nullptr);
  time_t due = last + cfg.minutes * 60;
  W action;
  bool ok;
  if (app) {
    auto &r = processResult;
    uu = r.message;
    if (r.attempted)
      action = L"尝试启动 UU；";
    if (r.handle) {
      watched = r.handle;
      launchedAt = r.attempted ? last : 0;
      if (!RegisterWaitForSingleObject(&waitToken, watched, appExited, window,
                                      INFINITE, WT_EXECUTEONLYONCE)) {
        logLine(L"进程监听不可用，保留定时检查 · " + to_wstring(GetLastError()));
        unwatch();
      }
    }
    ok = r.handle || watched;
    if (ok && launchedAt && last - launchedAt < 15)
      job.retry.due = 0;
    else if (ok)
      job.retry.reset();
  } else {
    auto &r = wifiResult;
    wifi = r.message;
    active = r.active;
    if (r.poweredOn)
      action = L"已自动开启 Wi-Fi 开关；";
    if (!r.scanNote.empty())
      action += r.scanNote + L"；";
    if (r.attempted)
      action += L"尝试连接 Wi-Fi；";
    ok = r.ok;
    if (ok)
      job.retry.reset();
    if (!r.backup)
      keepBackupUntil = 0;
    else {
      if (keepBackupUntil <= last || r.attempted)
        keepBackupUntil = due;
      due = keepBackupUntil;
    }
  }
  if (!ok) {
    action += to_wstring(job.retry.failed(last)) + L" 秒后重试；";
    due = job.retry.due;
  }
  logLine(job.reason + (app ? L"  UU  " : L"  Wi-Fi  ") + action +
          (app ? uu : wifi));
  bool follow = job.followup && ok;
  job.followup = false;
  schedule(job, follow ? last + 1 : due, follow ? L"事件复查" : L"定时检查 / 重试");
  status();
}

void notify() {
  tray.cbSize = sizeof(tray);
  tray.hWnd = window;
  tray.uID = 1;
  tray.uFlags = NIF_ICON | NIF_TIP | NIF_MESSAGE;
  tray.uCallbackMessage = TRAY;
  tray.hIcon = (HICON)LoadImageW(GetModuleHandleW(nullptr), MAKEINTRESOURCEW(101),
      IMAGE_ICON, GetSystemMetrics(SM_CXSMICON), GetSystemMetrics(SM_CYSMICON), LR_SHARED);
  if(!tray.hIcon) tray.hIcon=LoadIconW(GetModuleHandleW(nullptr), MAKEINTRESOURCEW(101));
  wcscpy(tray.szTip, paused ? L"StayOn · 已暂停" : L"StayOn · 运行中");
  if (!Shell_NotifyIconW(NIM_MODIFY, &tray))
    Shell_NotifyIconW(NIM_ADD, &tray);
}
void openUI() { launch(dir() + L"StayOn.exe"); }
LRESULT CALLBACK proc(HWND w, UINT msg, WPARAM wp, LPARAM lp) {
  static UINT taskbar = RegisterWindowMessageW(L"TaskbarCreated");
  if (msg == taskbar) {
    notify();
    return 0;
  }
  switch (msg) {
  case RELOAD: {
    auto c = Config::load();
    if (!c.valid())
      return 0;
    if (cfg.autoWifi != c.autoWifi && radio) {
      WlanCloseHandle(radio, nullptr);
      radio = nullptr;
    }
    cfg = c;
    paused = false;
    notify();
    reconfigure();
    return 1;
  }
  case RADIO_OFF:
  case NET_DOWN:
  case UU_EXIT: {
    if (paused || pending)
      return 0;
    bool app = msg == UU_EXIT;
    if (msg == RADIO_OFF && (!cfg.autoWifi || (netJob.reason == L"Wi-Fi 开关关闭" && !netJob.busy && netJob.due)))
      return 0;
    if (app && (!watched || WaitForSingleObject(watched, 0) == WAIT_TIMEOUT))
      return 0;
    Job &job = app ? appJob : netJob;
    W type = app ? L"UU 进程退出" : L"Wi-Fi 断开";
    if (msg == RADIO_OFF)
      type = L"Wi-Fi 开关关闭";
    logLine(L"收到事件 · " + type);
    auto now = time(nullptr);
    if (job.busy) {
      job.followup = true;
    } else if (app && launchedAt && now - launchedAt < 15) {
      auto delay = job.retry.failed(now);
      uu = L"启动后很快退出 · " + to_wstring(delay) + L" 秒后重试";
      logLine(L"UU " + uu);
      schedule(job, job.retry.due, L"UU 重试");
      status();
    } else if (msg == RADIO_OFF || job.retry.ready(now)) {
      schedule(job, now + 1, type);
      status();
    }
    return 0;
  }
  case SUPERVISOR_READY:
    if (!supervisor.attach(w, static_cast<DWORD>(wp)))
      logLine(L"恢复进程监听失败");
    else if (supervisor.failures)
      logLine(L"恢复进程已重新接管");
    return 0;
  case SUPERVISOR_EXIT: {
    W msg = supervisor.lost(w);
    if (!msg.empty())
      logLine(msg);
    return 0;
  }
  case WM_TIMER: {
    if (wp == SUPERVISOR_TIMER) {
      W msg = supervisor.restart(w);
      if (!msg.empty())
        logLine(msg);
      return 0;
    }
    if (wp != 1 && wp != 2)
      return 0;
    Job &job = wp == 1 ? appJob : netJob;
    if (!job.due || paused || pending)
      return 0;
    startJob(job, job.reason);
    status();
    return 0;
  }
  case CHECK:
    if (!paused && !busyNow())
      startBoth(L"手动检查");
    return 0;
  case DONE:
    finishJob(wp == 1 ? appJob : netJob);
    return 0;
  case PAUSE:
    paused = !paused;
    notify();
    reconfigure();
    logLine(paused ? L"已暂停守护" : L"已恢复守护");
    return 0;

  case TRAY:
    if (lp == WM_LBUTTONDBLCLK)
      openUI();
    if (lp == WM_RBUTTONUP || lp == WM_CONTEXTMENU) {
      HMENU m = CreatePopupMenu();
      AppendMenuW(m, 0, 1, L"打开 StayOn");
      AppendMenuW(m, (paused || busyNow()) ? MF_GRAYED : 0, 2, L"立即检查");
      AppendMenuW(m, 0, 3, paused ? L"恢复守护" : L"暂停守护");
      AppendMenuW(m, MF_SEPARATOR, 0, nullptr);
      AppendMenuW(m, 0, 4, L"退出守护");
      POINT p;
      GetCursorPos(&p);
      SetForegroundWindow(w);
      auto id = TrackPopupMenu(m, TPM_RETURNCMD | TPM_RIGHTBUTTON, p.x, p.y, 0,
                               w, nullptr);
      DestroyMenu(m);
      if (id == 1)
        openUI();
      else if (id)
        PostMessageW(w, id == 2 ? CHECK : id == 3 ? PAUSE : QUIT, 0, 0);
    }
    return 0;
  case QUIT:
  case WM_CLOSE:
    DestroyWindow(w);
    return 0;
  case WM_DESTROY:
    supervisor.clear(w);
    unwatch();
    if (radio) {
      WlanCloseHandle(radio, nullptr);
      radio = nullptr;
    }
    SetEvent(cancelEvent);
    Shell_NotifyIconW(NIM_DELETE, &tray);
    SetThreadExecutionState(ES_CONTINUOUS);
    PostQuitMessage(0);
    return 0;
  }
  return DefWindowProcW(w, msg, wp, lp);
}
void out(S s) {
  DWORD n;
  WriteFile(GetStdHandle(STD_OUTPUT_HANDLE), s.data(), s.size(), &n, nullptr);
}
int command(int n, wchar_t **v) {
  W op = v[1];
  HWND w = FindWindowW(guardClass, nullptr);
  if (op == L"scan" || op == L"list") {
    Wifi net;
    if (op == L"scan") {
      net.read(true);
      if (net.h) {
        auto problem = net.refresh(nullptr);
        if (net.error.empty())
          net.error = problem;
      }
    } else {
      net.read();
    }
    out(net.json());
    return 0;
  }
  if (op == L"pick") {
    wchar_t b[32768]{};
    OPENFILENAMEW f{};
    f.lStructSize = sizeof(f);
    f.hwndOwner = FindWindowW(uiClass, nullptr);
    f.lpstrFilter = L"应用程序 (*.exe)\0*.exe\0\0";
    f.lpstrFile = b;
    f.nMaxFile = 32768;
    f.lpstrTitle = L"选择 UU 远程被控端的程序文件";
    f.Flags = OFN_FILEMUSTEXIST | OFN_PATHMUSTEXIST | OFN_NOCHANGEDIR;
    if (GetOpenFileNameW(&f))
      out(u8(b));
    return 0;
  }
  if (op == L"settings") {
    ShellExecuteW(nullptr, L"open", L"ms-settings:network-wifi", nullptr,
                  nullptr, SW_SHOW);
    return 0;
  }
  if (op == L"location") {
    ShellExecuteW(nullptr, L"open", L"ms-settings:privacy-location", nullptr,
                  nullptr, SW_SHOW);
    return 0;
  }
  if (op == L"query") {
    auto user = sid();
    auto state = user.empty() ? -1 : taskState(L"StayOn-" + user);
    out(state < 0 ? "unknown" : flag(state == 2));
    return 0;
  }
  if (op == L"status") {
    S s = readData(L"status.json");
    out(w && !s.empty() ? s : "{}");
    return 0;
  }
  if (op == L"check" || op == L"pause" || op == L"quit") {
    if (w)
      PostMessageW(w,
                   op == L"check"   ? CHECK
                   : op == L"pause" ? PAUSE
                                    : QUIT,
                   0, 0);
    return 0;
  }
  if (op == L"remove") {
    if (w)
      SendMessageTimeoutW(w, QUIT, 0, 0, SMTO_ABORTIFHUNG, 3000, nullptr);
    auto ui = FindWindowW(uiClass, nullptr);
    if (ui)
      PostMessageW(ui, WM_CLOSE, 0, 0);
    HANDLE stop =
        OpenEventW(EVENT_MODIFY_STATE, FALSE, L"Local\\StayOn.Stop.1");
    if (stop) {
      SetEvent(stop);
      CloseHandle(stop);
    }
    if (!setAutostart(false))
      return 3;
    Sleep(800);
    return 0;
  }
  if (op == L"save" && n >= 7 && n <= 9) {
    Config c{v[2], v[3], _wtoi(v[4]), W(v[5]) == L"1"};
    if (n >= 8)
      c.backup = v[7];
    c.autoWifi = n == 9 ? W(v[8]) == L"1" : Config::load().autoWifi;
    if (!c.backup.empty() &&
        (c.backup == c.profile || c.backup.find_first_of(L"\r\n") != W::npos)) {
      out(u8(L"主网络与备用网络不能相同"));
      return 1;
    }
    bool autostart = W(v[6]) == L"1";
    if (!c.valid() || !exists(c.exe) || c.exe.size() < 5 ||
        _wcsicmp(c.exe.c_str() + c.exe.size() - 4, L".exe") ||
        c.exe.find(L"\\") != 2 || c.exe[1] != L':' ||
        c.profile.find_first_of(L"\r\n") != W::npos ||
        !_wcsnicmp(dir().c_str(), c.exe.c_str(), dir().size())) {
      out(u8(L"请从本地磁盘选择有效的 UU 远程 exe 文件"));
      return 1;
    }
    if (!store(L"settings.txt", c.pack())) {
      out(u8(L"无法写入本地配置"));
      return 2;
    }
    bool task = W(v[6]) == L"keep" || setAutostart(autostart);
    if (w) {
      DWORD_PTR result = 0;
      if (!SendMessageTimeoutW(w, RELOAD, 0, 0, SMTO_ABORTIFHUNG, 4000, &result)
          || !result) {
        out(u8(L"已写入设置，后台未确认更新，请检查守护状态"));
        return 4;
      }
    } else {
      if (task && autostart && scheduler(L"run")) {
        for (int i = 0; i < 30 && !FindWindowW(guardClass, nullptr); i++)
          Sleep(100);
      }
      if (!FindWindowW(guardClass, nullptr) &&
          !launch(dir() + L"Recovery.exe")) {
        out(u8(L"启动后台进程失败"));
        return 4;
      }
    }
    if (!task) {
      out(u8(L"已保存设置，但更改登录自启动失败，请检查任务计划程序权限"));
      return 3;
    }
    return 0;
  }
  return 1;
}
int WINAPI wWinMain(HINSTANCE h, HINSTANCE, PWSTR, int) {
  int n;
  auto argv = CommandLineToArgvW(GetCommandLineW(), &n);
  bool recovered = n == 2 && W(argv[1]) == L"recovered";
  if (n > 1 && !recovered)
    return command(n, argv);
  LocalFree(argv);
  HANDLE lock = CreateMutexW(nullptr, FALSE, L"Local\\StayOn.Agent.1");
  if (!lock || GetLastError() == ERROR_ALREADY_EXISTS)
    return 0;
  cfg = Config::load();
  if (!cfg.valid()) {
    openUI();
    return 0;
  }
  WNDCLASSW wc{};
  wc.hInstance = h;
  wc.lpfnWndProc = proc;
  wc.lpszClassName = guardClass;
  RegisterClassW(&wc);
  cancelEvent = CreateEventW(nullptr, TRUE, FALSE, nullptr);
  window = CreateWindowW(guardClass, L"", WS_POPUP, 0, 0, 0, 0, nullptr,
                         nullptr, h, nullptr);
  if (!window)
    return 2;
  notify();
  logLine(recovered ? L"后台异常退出后已重新启动" : L"后台守护已启动");
  power();
  startBoth(L"启动检查");
  MSG m;
  while (GetMessageW(&m, nullptr, 0, 0) > 0) {
    TranslateMessage(&m);
    DispatchMessageW(&m);
  }
  for (auto job : {&appJob, &netJob})
    if (job->worker.joinable())
      job->worker.join();
  CloseHandle(cancelEvent);
  CloseHandle(lock);
  return 0;
}
