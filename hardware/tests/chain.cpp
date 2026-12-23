#include "Controller.h"
#include "Node.h"

#define CHECK(expr) do { if (!(expr)) { printf("FAIL line %d: %s\n",__LINE__,#expr); exit(1); } } while (0)
using namespace flap;
using namespace controller;
Node nodes[17];
HardwareSerial up[17],down[17];
uint32_t clockMs=0, started[17];
int angle[17], turn[17];
uint32_t millis() { return clockMs; }

// Each UART consumes at most one byte per millisecond. Advance actual motor
// state machines throughout scans and transfers, with different gear ratios.
void delay(int ms) {
  while (ms--) {
    ++clockMs;
    for (int i=16;i>=0;--i) {
      Node& node=nodes[i];
      Drum& d=node.drum;
      node.hallActive=angle[i]<25;
      State before=d.state;
      node.service(up[i],down[i],clockMs);
      if (before==Ready && d.state==Moving) started[i]=clockMs;
      auto old=d.coils;
      d.tick(clockMs*1000,node.hallActive);
      if (old!=d.coils && d.coils) angle[i]=(angle[i]+1)%turn[i];
    }
  }
}

void connect(HardwareSerial& a, HardwareSerial& b) {
  a.peer=&b;
  b.peer=&a;
}

void runTest(int width) {
  char line[12];
  snprintf(line,sizeof line,"test %d",width);
  input(line);
  int seen=0;
  for (int cycles=0;testStep && cycles<400;cycles++) {
    refresh();
    if (confirmed && testStep>seen) {
      ++seen;
      CHECK(testStep==seen);
      for (int i=0;i<width;i++) {
        int digit=desired[width-1-i]-'0';
        CHECK(nodes[i].drum.digit==digit);
        CHECK(angle[i]==2+(turn[i]*digit+5)/10);
      }
    }
    delay(1500);
  }
  CHECK(!testStep && confirmed && seen==width+6);
  printf("%d modules, %d patterns passed\n",width,seen);
}

int main() {
  setup();
  CHECK(!scan());
  for (int i=0;i<17;i++) {
    connect(i ? down[i-1] : chain,up[i]);
    turn[i]=(i%2 ? 4076 : 2048)+i;
    nodes[i].drum.command(Calibrate);
  }
  CHECK(!scan());
  down[15].peer=nullptr;
  delay(26000);
  CHECK(scan() && count==16);
  CHECK(issue(16,Status));
  CHECK(!issue(16,Set,10));
  runTest(16);
  // Last pattern is a simultaneous all-nine to zero wrap.
  for (int i=0;i<16;i++) CHECK(abs(int(started[i]-started[0]))<15);

  down[3].peer=nullptr;
  input("7");
  refresh();
  refresh();
  CHECK(count==4 && !confirmed && nodes[0].drum.digit==0);
  runTest(4);
  input("12345");
  refresh();
  CHECK(!confirmed && nodes[0].drum.state==Ready);
  input("4321");
  CHECK(scan());
  down[1].peer=nullptr; // broken forward path after discovery
  CHECK(!updateAll(4));
  for (int i=0;i<4;i++) CHECK(nodes[i].drum.state==Ready && nodes[i].drum.digit==0);
  connect(down[1],up[2]);
  CHECK(scan());
  up[2].peer=nullptr; // lost return path can start only the far pair
  CHECK(!updateAll(4));
  CHECK(nodes[0].drum.state==Ready && nodes[3].drum.state==Moving);
  connect(down[1],up[2]);
  delay(14000);
  refresh();
  CHECK(!confirmed);
  delay(14000);
  refresh();
  CHECK(confirmed);
  for (int i=0;i<4;i++) CHECK(nodes[i].drum.digit==i+1);

  down[1].peer=nullptr;
  runTest(2);
  input("99");
  refresh();
  delay(100);
  CHECK(nodes[0].drum.state==Moving && nodes[1].drum.state==Moving);
  input("stop");
  delay(50);
  CHECK(nodes[0].drum.state==Stopped && nodes[1].drum.state==Stopped);
  CHECK(scan() && (modules[1].value & ~hallFlag)==2048);
  input("test 3");
  refresh();
  delay(60001);
  refresh();
  CHECK(!testStep && !confirmed && !desired[0]);
  puts("Width guard, overflow, link loss, recovery, stop and timeout passed");
}
