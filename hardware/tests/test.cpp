#include "Drum.h"
#include <assert.h>
#include <initializer_list>
#include <stdio.h>
#include <string.h>
using namespace flap;

struct Rig {
  Drum drum;
  int angle, turn;
  uint32_t now = 0xffff0000;
  int steps = 0;
  Rig(int start, int revolution) : angle(start), turn(revolution) {}
  void tick(bool sensor) {
    auto old = drum.coils;
    drum.tick(now+=2500,sensor);
    if (drum.coils && old!=drum.coils) {
      angle=(angle+1)%turn;
      ++steps;
    }
  }
  void run(bool hide=false) {
    for (int i=0; i<11000 && drum.state>Ready && drum.state<NoEdge; ++i)
      tick(!hide && angle < 40);
    assert(!drum.coils);
  }
};

struct Port {
  uint8_t bytes[8];
  void write(uint8_t* data,size_t n) { assert(n==8); memcpy(bytes,data,n); }
};

int main() {
  for (int turn : {2048,4076,4096}) {
    for (int start : {0,20,44,1700}) {
      Rig r(start,turn);
      assert(!r.drum.command(Set,1));
      r.drum.command(Calibrate);
      assert(!r.drum.command(Set,1));
      r.run();
      assert(r.drum.period==turn && r.angle==2 && r.drum.digit==0);
      assert(!r.drum.command(Set,10));
      for (int d : {1,2,9,0,8,4,4,0,5,3}) {
        int before=r.steps;
        assert(r.drum.command(Set,d));
        r.run();
        assert(r.steps-before < turn && r.drum.state==Ready && r.drum.digit==d);
        assert(r.angle == 2+(d*turn+5)/10);
      }
      r.drum.command(Set,0);
      r.run(true);
      assert(r.drum.state==NoEdge);
      r.drum.command(Home);
      r.run();
      assert(r.drum.digit==0);
      r.drum.command(Set,9);
      r.tick(true);
      r.drum.command(Stop);
      assert(!r.drum.coils && !r.drum.command(Set,2));
    }
  }
  for (int level=0; level<2; ++level) {
    Rig r(0,4096);
    r.drum.command(Home);
    for (int i=0;i<5100;i++) r.tick(i==50 ? !level : level);
    assert(r.drum.state==NoEdge && !r.drum.coils);
  }
  Rig shortTurn(50,800);
  shortTurn.drum.command(Calibrate);
  shortTurn.run();
  assert(shortTurn.drum.state==BadPeriod);
  assert(digitAt("42",2,1)==2 && digitAt("42",2,2)==4 && digitAt("42",2,3)==0);

  Parser p;
  Frame f;
  Port port;
  send(port,{0xaa,Set,1,0,9});
  for (int i=0;i<8;i++) assert(!p.push(port.bytes[i]^(i==5),0,f));
  for (int i=0;i<3;i++) assert(!p.push(port.bytes[i],1,f));
  for (int i=0;i<8;i++) assert(p.push(port.bytes[i],2,f)==(i==7));
  assert(f.seq==0xaa && f.cmd==Set && f.pos==1 && f.value==9);
  p.push(0xaa,3,f);
  for (int i=0;i<8;i++) assert(p.push(port.bytes[i],100,f)==(i==7));
  puts("Drum and protocol tests passed");
}
