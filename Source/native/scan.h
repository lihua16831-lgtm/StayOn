#pragma once
#include "common.h"
#include <wlanapi.h>

// One batch per refresh. The guard's long-lived disconnect listener uses a
// separate client handle. No timer or listener is kept between refreshes.
class WifiScan {
  enum : LONG { idle, pending, complete, failed };
  struct Request {
    GUID id;
    LONG state = idle;
  };
  std::vector<Request> requests;
  HANDLE changed = nullptr, client = nullptr;

  static void WINAPI notify(PWLAN_NOTIFICATION_DATA data, PVOID context) {
    if (!data || data->NotificationSource != WLAN_NOTIFICATION_SOURCE_ACM)
      return;
    auto code = data->NotificationCode;
    if (code != wlan_notification_acm_scan_complete &&
        code != wlan_notification_acm_scan_fail)
      return;
    auto &scan = *static_cast<WifiScan *>(context);
    for (auto &r : scan.requests) {
      if (!IsEqualGUID(r.id, data->InterfaceGuid))
        continue;
      LONG result = code == wlan_notification_acm_scan_complete ? complete : failed;
      if (InterlockedCompareExchange(&r.state, result, pending) == pending)
        SetEvent(scan.changed);
      break;
    }
  }

public:
  WifiScan() = default;
  WifiScan(const WifiScan &) = delete;
  WifiScan &operator=(const WifiScan &) = delete;
  bool refreshed(const GUID &id) {
    for (auto &r : requests)
      if (IsEqualGUID(r.id, id))
        return InterlockedCompareExchange(&r.state, idle, idle) == complete;
    return false;
  }
  ~WifiScan() {
    if (client) {
      // Drain callbacks before releasing their context and event.
      WlanRegisterNotification(client, WLAN_NOTIFICATION_SOURCE_NONE, FALSE,
                               nullptr, nullptr, nullptr, nullptr);
      WlanCloseHandle(client, nullptr);
    }
    if (changed)
      CloseHandle(changed);
  }

  DWORD run(const WLAN_INTERFACE_INFO_LIST &interfaces, HANDLE cancel) {
    if (!interfaces.dwNumberOfItems)
      return ERROR_NOT_FOUND;
    for (DWORD i = 0; i < interfaces.dwNumberOfItems; ++i)
      requests.push_back({interfaces.InterfaceInfo[i].InterfaceGuid});
    changed = CreateEventW(nullptr, FALSE, FALSE, nullptr);
    if (!changed)
      return GetLastError();
    DWORD version = 0;
    DWORD rc = WlanOpenHandle(2, nullptr, &version, &client);
    if (rc)
      return rc;
    rc = WlanRegisterNotification(client, WLAN_NOTIFICATION_SOURCE_ACM, FALSE,
                                  notify, this, nullptr, nullptr);
    if (rc)
      return rc;
    // Some connected adapters report completion after the usual 4 seconds.
    // Use a shared upper bound, waking immediately on completion or pause.
    const auto deadline = GetTickCount64() + 8000;
    DWORD error = ERROR_SUCCESS;
    for (auto &r : requests) {
      if (cancel && WaitForSingleObject(cancel, 0) != WAIT_TIMEOUT)
        return ERROR_CANCELLED;
      InterlockedExchange(&r.state, pending);
      rc = WlanScan(client, &r.id, nullptr, nullptr, nullptr);
      if (rc) {
        InterlockedExchange(&r.state, failed);
        error = rc;
      }
    }
    HANDLE events[] = {cancel, changed};
    for (;;) {
      bool waiting = false, success = false;
      for (auto &r : requests) {
        LONG state = InterlockedCompareExchange(&r.state, idle, idle);
        waiting |= state == pending;
        success |= state == complete;
      }
      if (!waiting)
        return success ? ERROR_SUCCESS : (error ? error : ERROR_GEN_FAILURE);
      auto now = GetTickCount64();
      if (now >= deadline)
        return success ? ERROR_SUCCESS : ERROR_TIMEOUT;
      DWORD ms = static_cast<DWORD>(deadline - now);
      DWORD result = cancel ? WaitForMultipleObjects(2, events, FALSE, ms)
                            : WaitForSingleObject(changed, ms);
      if (cancel && result == WAIT_OBJECT_0)
        return ERROR_CANCELLED;
      if (result == WAIT_FAILED)
        return GetLastError();
    }
  }
};
