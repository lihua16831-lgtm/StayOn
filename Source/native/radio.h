#pragma once
#include "common.h"
#include <wlanapi.h>

namespace wifiPower {
using Phys = std::vector<WLAN_PHY_RADIO_STATE>;
inline DWORD read(HANDLE client, const GUID &id, Phys &out) {
  DWORD size = 0;
  void *data = nullptr;
  auto rc = WlanQueryInterface(client, &id, wlan_intf_opcode_radio_state,
                               nullptr, &size, &data, nullptr);
  if (rc)
    return rc;
  auto *state = static_cast<WLAN_RADIO_STATE *>(data);
  auto n = size >= sizeof(DWORD) ? state->dwNumberOfPhys : 0;
  if (n && n <= WLAN_MAX_PHY_INDEX &&
      size >= offsetof(WLAN_RADIO_STATE, PhyRadioState) + n * sizeof(WLAN_PHY_RADIO_STATE))
    out.assign(state->PhyRadioState, state->PhyRadioState + n);
  else
    rc = ERROR_INVALID_DATA;
  WlanFreeMemory(data);
  return rc;
}

// Never write the system flight-mode flag. If its state cannot be determined,
// leave the software radio alone rather than guessing why it is off.
inline int flightMode() {
  DWORD state = 0, size = sizeof(state);
  auto rc = RegGetValueW(HKEY_LOCAL_MACHINE,
      L"SYSTEM\\CurrentControlSet\\Control\\RadioManagement\\SystemRadioState",
      nullptr, RRF_RT_REG_DWORD, nullptr, &state, &size);
  return rc == ERROR_SUCCESS ? (state ? 1 : 0) : -1;
}
enum class Decision { unchanged, blocked, unknown, enable };
inline Decision decide(const Phys &phys, int flight) {
  if (phys.empty())
    return Decision::unknown;
  for (const auto &p : phys)
    if (p.dot11SoftwareRadioState == dot11_radio_state_on)
      return Decision::unchanged;
  for (const auto &p : phys) {
    if (p.dot11HardwareRadioState == dot11_radio_state_off || flight == 1)
      return Decision::blocked;
    if (p.dot11SoftwareRadioState != dot11_radio_state_off ||
        p.dot11HardwareRadioState != dot11_radio_state_on || flight != 0)
      return Decision::unknown;
  }
  return Decision::enable;
}
template<class Set>
DWORD switchOn(const Phys &phys, HANDLE cancel, Set set) {
  for (auto p : phys) {
    if (WaitForSingleObject(cancel, 0) != WAIT_TIMEOUT)
      return ERROR_CANCELLED;
    p.dot11SoftwareRadioState = dot11_radio_state_on;
    p.dot11HardwareRadioState = dot11_radio_state_unknown;
    DWORD rc = set(p);
    if (rc)
      return rc;
  }
  return ERROR_SUCCESS;
}
inline W ensureOn(HANDLE client, const GUID &id, HANDLE cancel, bool &changed) {
  Phys phys;
  auto rc = read(client, id, phys);
  if (rc)
    return L"无法查询 Wi-Fi 开关 · " + to_wstring(rc);
  switch (decide(phys, flightMode())) {
  case Decision::unchanged: return {};
  case Decision::blocked: return L"飞行模式或硬件开关已关闭无线，未自动开启";
  case Decision::unknown: return L"无法确认无线电或飞行模式状态，未自动开启";
  case Decision::enable: break;
  }
  rc = switchOn(phys, cancel, [&](WLAN_PHY_RADIO_STATE &p) {
    return WlanSetInterface(client, &id, wlan_intf_opcode_radio_state,
                            sizeof(p), &p, nullptr);
  });
  if (rc == ERROR_ACCESS_DENIED)
    return L"Windows 拒绝开启 Wi-Fi，请检查权限 · 5";
  if (rc)
    return L"自动开启 Wi-Fi 失败 · " + to_wstring(rc);
  for (int i = 0; i < 12; ++i) {
    if (WaitForSingleObject(cancel, 250) != WAIT_TIMEOUT)
      return L"已取消";
    if (!read(client, id, phys) &&
        std::all_of(phys.begin(), phys.end(), [](const auto &p) {
          return p.dot11SoftwareRadioState == dot11_radio_state_on &&
                 p.dot11HardwareRadioState == dot11_radio_state_on;
        })) {
      changed = true;
      return {};
    }
  }
  return L"Wi-Fi 开关未确认开启";
}
} // namespace wifiPower
