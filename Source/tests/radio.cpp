#include "../native/radio.h"
#include "../native/storage.h"
#include <cassert>
int main() {
  using namespace wifiPower;
  Phys both = {{0, dot11_radio_state_off, dot11_radio_state_on},
               {1, dot11_radio_state_off, dot11_radio_state_on}};
  assert(decide(both,0)==Decision::enable);
  assert(decide(both,1)==Decision::blocked);
  assert(decide(both,-1)==Decision::unknown);
  assert(decide({},0)==Decision::unknown);
  Phys mixed=both;
  mixed[0].dot11SoftwareRadioState=dot11_radio_state_on;
  assert(decide(mixed,0)==Decision::unchanged);
  mixed=both;
  mixed[1].dot11HardwareRadioState=dot11_radio_state_off;
  assert(decide(mixed,0)==Decision::blocked);
  mixed[1].dot11HardwareRadioState=dot11_radio_state_unknown;
  assert(decide(mixed,0)==Decision::unknown);
  auto cancel=CreateEventW(nullptr,TRUE,FALSE,nullptr);
  int calls=0;
  auto set=[&](const WLAN_PHY_RADIO_STATE &p) {
    assert(p.dot11SoftwareRadioState==dot11_radio_state_on);
    assert(p.dwPhyIndex==calls++);
    return ERROR_SUCCESS;
  };
  assert(switchOn(both,cancel,set)==0 && calls==2);
  assert(switchOn(both,cancel,[](auto){return ERROR_ACCESS_DENIED;})==5);
  SetEvent(cancel);
  assert(switchOn(both,cancel,set)==ERROR_CANCELLED && calls==2);
  CloseHandle(cancel);
  Config cfg{L"C:\\App.exe",L"Home",5,true,L""};
  assert(!cfg.autoWifi);
  cfg.autoWifi=true;
  assert(cfg.pack()=="C:\\App.exe\nHome\n5\n1\n\n1");
}
