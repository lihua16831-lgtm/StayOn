#pragma once
#include "common.h"

// Keep the backup until its next regular check. Recheck the primary after
// a timeout, since a delayed connection may have completed in the meantime.
struct WifiResult {
  W message, active;
  bool ok = false, backup = false, attempted = false;
  bool poweredOn = false;
};
template<class Adapter>
WifiResult recoverWifi(Adapter &net, const W &primary, const W &backup,
                       bool keepBackup, HANDLE cancel, bool autoWifi = false) {
  net.read(false, true);
  if (autoWifi && net.active.empty() &&
      WaitForSingleObject(cancel, 0) == WAIT_TIMEOUT)
    net.prepareRadio(cancel);
  auto connected = [&](const W &profile, bool secondary, W msg = {}) {
    W name = net.connectedName(profile);
    if (msg.empty())
      msg = (secondary ? L"备用 · " : L"已连接 · ") + name;
    return WifiResult{msg, name, true, secondary, net.attempted};
  };
  if (net.ok(primary))
    return connected(primary, false);
  if (keepBackup && !backup.empty() && net.ok(backup))
    return connected(backup, true);
  if (!net.error.empty())
    return {net.error, net.active};
  net.read(false);
  W msg = net.restore(primary, cancel);
  if (net.ok(primary))
    return connected(primary, false, msg);
  if (!backup.empty() && WaitForSingleObject(cancel, 0) == WAIT_TIMEOUT) {
    if (net.attempted)
      net.read(false);
    if (net.ok(primary))
      return connected(primary, false);
    if (net.ok(backup))
      return connected(backup, true, L"备用 · " + net.connectedName(backup) +
                       L"（主网络 " + msg + L"）");
    if (net.error.empty()) {
      auto fallback = net.restore(backup, cancel);
      if (net.ok(backup))
        return connected(backup, true, L"备用 · " + net.connectedName(backup) +
                         L"（主网络 " + msg + L"）");
      msg += L" / 备用 " + fallback;
    }
  }
  return {msg, net.active, false, false, net.attempted};
}
