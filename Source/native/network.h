#pragma once
#include "common.h"
#include "restore.h"
#include "radio.h"
#include "scan.h"
#include <wlanapi.h>
struct Network {
  W name, profile;
  GUID id{};
  int quality = -1;
  bool connected = false, visible = false;
};
struct Wifi {
  HANDLE h = nullptr;
  std::vector<Network> list;
  W error, active, scanNote;
  GUID idleAdapter{};
  bool singleIdle = false, poweredOn = false;
  ~Wifi() {
    if (h)
      WlanCloseHandle(h, nullptr);
  }
  void err(DWORD e) {
    if (e == ERROR_NDIS_DOT11_POWER_STATE_INVALID) {
      error = L"Wi-Fi 开关已关闭";
      return;
    }
    error = e == ERROR_ACCESS_DENIED
                ? L"无法读取 Wi-Fi，请检查 Windows 定位权限"
                : L"Wi-Fi 读取失败 · " + to_wstring(e);
  }
  void read(bool currentOnly = false) {
    singleIdle = false;
    list.clear();
    active.clear();
    error.clear();
    DWORD v, e;
    if (!h && (e = WlanOpenHandle(2, nullptr, &v, &h))) {
      err(e);
      return;
    }
    WLAN_INTERFACE_INFO_LIST *all = nullptr;
    if ((e = WlanEnumInterfaces(h, nullptr, &all))) {
      err(e);
      return;
    }
    if (!all->dwNumberOfItems)
      error = L"未找到无线网卡";
    for (DWORD i = 0; i < all->dwNumberOfItems; ++i) {
      auto &it = all->InterfaceInfo[i];
      auto id = it.InterfaceGuid;
      if (all->dwNumberOfItems == 1 &&
          (it.isState == wlan_interface_state_disconnected ||
           it.isState == wlan_interface_state_not_ready)) {
        idleAdapter = id;
        singleIdle = true;
      }
      W current, currentName;
      if (it.isState == wlan_interface_state_connected) {
        DWORD sz = 0;
        void *data = nullptr;
        e = WlanQueryInterface(h, &id, wlan_intf_opcode_current_connection,
                               nullptr, &sz, &data, nullptr);
        if (!e) {
          auto *info = (WLAN_CONNECTION_ATTRIBUTES *)data;
          current = info->strProfileName;
          auto &ssid = info->wlanAssociationAttributes.dot11Ssid;
          active = wide(S((char *)ssid.ucSSID, ssid.uSSIDLength));
          if (active.empty())
            active = current;
          currentName = active;
          WlanFreeMemory(data);
        } else
          err(e);
      } else if (it.isState != wlan_interface_state_disconnected) {
        error = L"无线网卡状态变化中，稍后重试";
      }
      if (!current.empty())
        list.push_back({currentName, current, id, -1, true, false});
      if (currentOnly)
        continue;
      WLAN_AVAILABLE_NETWORK_LIST *avail = nullptr;
      e = WlanGetAvailableNetworkList(h, &id, 0, nullptr, &avail);
      if (!e) {
        for (DWORD j = 0; j < avail->dwNumberOfItems; j++) {
          auto &n = avail->Network[j];
          S raw((char *)n.dot11Ssid.ucSSID, n.dot11Ssid.uSSIDLength);
          W name = wide(raw);
          if (name.empty())
            name = wide(raw, CP_ACP);
          W p = n.strProfileName;
          if (name.empty())
            name = p;
          if (name.empty())
            continue;
          bool conn = !current.empty() && p == current;
          if (conn) {
            auto row = std::find_if(list.begin(), list.end(), [&](const auto &item) {
              return item.connected && IsEqualGUID(id, item.id);
            });
            row->quality = int(n.wlanSignalQuality);
            row->visible = true;
          } else {
            list.push_back({name, p, id, int(n.wlanSignalQuality), false, true});
          }
        }
        WlanFreeMemory(avail);
      } else
        err(e);
      WLAN_PROFILE_INFO_LIST *profiles = nullptr;
      if (!(e = WlanGetProfileList(h, &id, nullptr, &profiles))) {
        for (DWORD j = 0; j < profiles->dwNumberOfItems; ++j) {
          W p = profiles->ProfileInfo[j].strProfileName;
          if (std::none_of(list.begin(), list.end(), [&](auto &n) {
                return n.profile == p && IsEqualGUID(id, n.id);
              }))
            list.push_back({p, p, id, -1, p == current, false});
        }
        WlanFreeMemory(profiles);
      } else if (error.empty())
        err(e);
    }
    WlanFreeMemory(all);
    std::stable_sort(list.begin(), list.end(), [](auto &a, auto &b) {
      if (a.connected != b.connected)
        return a.connected;
      if (a.visible != b.visible)
        return a.visible;
      if (a.profile.empty() != b.profile.empty())
        return !a.profile.empty();
      return a.quality > b.quality;
    });
  }
  W refresh(HANDLE cancel) {
    WifiScan scan;
    WLAN_INTERFACE_INFO_LIST *all = nullptr;
    DWORD rc = WlanEnumInterfaces(h, nullptr, &all);
    if (!rc) {
      rc = scan.run(*all, cancel);
      WlanFreeMemory(all);
    }
    if (rc == ERROR_CANCELLED)
      return L"已取消";
    // Association may have changed while the driver was scanning.
    read();
    if (rc) {
      if (rc == ERROR_ACCESS_DENIED)
        scanNote = L"扫描被拒绝，请检查 Windows 定位权限";
      else if (rc == ERROR_TIMEOUT)
        scanNote = L"Wi-Fi 扫描超时";
      else
        scanNote = L"Wi-Fi 扫描失败 · " + to_wstring(rc);
      return scanNote;
    }
    scanNote = L"已主动扫描";
    for (auto &n : list)
      if (!n.connected && !scan.refreshed(n.id))
        n.visible = false;
    return {};
  }
  void prepareRadio(HANDLE cancel) {
    // Do not power an unrelated second adapter or touch an active connection.
    if (!singleIdle || !active.empty())
      return;
    auto problem = wifiPower::ensureOn(h, idleAdapter, cancel, poweredOn);
    if (!problem.empty()) {
      error = problem;
      return;
    }
    if (!poweredOn)
      return;
    // Allow automatic reassociation first. Recovery scans once if still needed.
    for (int i = 0; i < 10; ++i) {
      if (WaitForSingleObject(cancel, 450) != WAIT_TIMEOUT) {
        error = L"已取消";
        return;
      }
      read(true);
      if (!active.empty())
        break;
    }
  }
  S json() {
    S a = "{\"error\":" + q(error) + ",\"active\":" + q(active) + ",\"list\":[";
    bool first = true;
    for (auto &n : list) {
      if (!first)
        a += ',';
      first = false;
      a += "{\"name\":" + q(n.name) + ",\"profile\":" + q(n.profile) +
           ",\"quality\":" + std::to_string(n.quality) +
           ",\"current\":" + (n.connected ? "true" : "false") + "}";
    }
    return a + "]}";
  }
  bool ok(const W &p) {
    for (auto &n : list)
      if (n.connected && n.profile == p)
        return true;
    return false;
  }
  W connectedName(const W &p) const {
    for (const auto &n : list)
      if (n.connected && n.profile == p)
        return n.name;
    return {};
  }
  bool attempted = false;
  W restore(const W &p, HANDLE cancel) {
    if (ok(p))
      return L"已连接 · " + connectedName(p);
    if (!error.empty())
      return error;
    bool saved = false;
    for (auto &n : list)
      if (n.profile == p) {
        saved = true;
        if (!n.visible)
          continue;
        if (WaitForSingleObject(cancel, 0) == WAIT_OBJECT_0)
          return L"已暂停";
        WLAN_CONNECTION_PARAMETERS params{};
        params.wlanConnectionMode = wlan_connection_mode_profile;
        params.strProfile = p.c_str();
        params.dot11BssType = dot11_BSS_type_infrastructure;
        GUID id = n.id;
        attempted = true;
        auto e = WlanConnect(h, &id, &params, nullptr);
        if (e)
          return L"连接请求失败 · " + to_wstring(e);
        for (int k = 0; k < 12; ++k) {
          if (WaitForSingleObject(cancel, 1000) == WAIT_OBJECT_0)
            return L"已暂停";
          read(true);
          if (ok(p))
            return L"已恢复 · " + connectedName(p);
        }
        return error.empty() ? L"连接超时 · " + p : error;
      }
    return saved ? L"目标不在范围内 · " + p : L"未找到已保存网络 · " + p;
  }
};
