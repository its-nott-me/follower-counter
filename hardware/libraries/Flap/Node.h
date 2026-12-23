#pragma once
#include "Drum.h"

namespace flap {
struct Node {
  Drum drum;
  bool hallActive = false;
  uint8_t position = 0;
  Parser fromController, fromNext;

  template<class Port>
  void service(Port& upstream, Port& downstream, uint32_t now) {
    Frame f;
    if (upstream.available() && fromController.push(upstream.read(),now,f))
      request(upstream,downstream,f);
    if (downstream.available() && fromNext.push(downstream.read(),now,f)
        && (f.cmd & reply) && f.pos > position) send(upstream,f);
  }

  template<class Port>
  void request(Port& upstream, Port& downstream, Frame f) {
    if (f.cmd & reply) return;
    if (f.cmd == Discover) {
      position = f.pos;
      if (!position || position > limit+1) { position = 0; return; }
    } else if (f.pos != position || !position) {
      if (position && f.pos > position) send(downstream,f);
      return;
    }
    bool accepted = drum.command(f.cmd,f.value);
    uint16_t data = drum.digit;
    uint8_t state = accepted ? drum.state : Rejected;
    if (f.cmd == Discover) {
      state |= (drum.digit & 15)<<4;
      data = drum.period | (hallActive ? hallFlag : 0);
    }
    send(upstream,{f.seq,uint8_t(f.cmd|reply),position,state,data});
    if (f.cmd == Discover && position <= limit) {
      ++f.pos;
      send(downstream,f);
    }
  }
};
}
