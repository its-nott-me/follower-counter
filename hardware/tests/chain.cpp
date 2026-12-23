#include "Controller.h"
#include "Node.h"
#include <assert.h>

using namespace flap;
Node nodes[17];
HardwareSerial up[17],down[17];
uint32_t clockMs=0;
uint32_t millis() { return clockMs; }
void delay(int ms) {
  while (ms--) {
    ++clockMs;
    for (int i=0;i<17;i++) nodes[i].service(up[i],down[i],clockMs);
  }
}

void connect(HardwareSerial& a, HardwareSerial& b) {
  a.peer=&b;
  b.peer=&a;
}

void settle(int n) {
  for (int i=0;i<n;i++) {
    Drum& d=nodes[i].drum;
    for (int k=0;k<6000 && d.state!=Ready;k++)
      d.tick(3000u*k,false);
    assert(d.state==Ready);
  }
}

int main() {
  using namespace controller;
  setup();
  assert(!scan());
  for (int i=0;i<17;i++) {
    connect(i ? down[i-1] : chain,up[i]);
    nodes[i].drum.command(Calibrate);
    for (int k=0;k<5000;k++) nodes[i].drum.tick(3000u*k,k%2048<30);
  }
  assert(!scan()); // excess module
  down[15].peer=nullptr;
  assert(scan() && count==16);
  assert(issue(16,Status));
  assert(!issue(16,Set,10));
  down[1].peer=nullptr;
  input("42");
  refresh();
  refresh();
  assert(count==2 && !confirmed);
  settle(2);
  refresh();
  assert(confirmed && nodes[0].drum.digit==2 && nodes[1].drum.digit==4);
  input("123");
  refresh();
  assert(!confirmed && nodes[0].drum.state==Ready && nodes[1].drum.state==Ready);
  down[0].peer=nullptr;
  refresh();
  assert(count==1);
  input("7");
  refresh();
  settle(1);
  refresh();
  assert(confirmed && nodes[0].drum.digit==7);
  connect(down[0],up[1]);
  refresh();
  refresh();
  assert(nodes[1].drum.state==Moving); // leading zero requires crossing index
  input("stop");
  assert(nodes[0].drum.state==Stopped && nodes[1].drum.state==Stopped);
  nodes[0].hallActive=true;
  assert(scan() && modules[1].value==(hallFlag|2048));
  puts("Controller and UART chain tests passed");
}
