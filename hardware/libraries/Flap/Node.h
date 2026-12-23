#pragma once
#include "Drum.h"

namespace flap {
struct Node {
  Drum drum;
  bool hallActive = false;
  uint8_t position = 0;
  Parser fromController, fromNext;
  uint8_t pending = 255, batch = 0, width = 0;
  bool waiting = false, scheduled = false;
  uint32_t stagedAt = 0, startAt = 0;

  // The last digit sends the commit back through the validated path.
  // Compensate for the remaining upstream hops (80 UART bits per frame).
  void schedule(uint32_t now) {
    waiting = false;
    scheduled = true;
    startAt = now + (position * 80000UL + baud/2) / baud;
  }

  template<class Port>
  void service(Port& upstream, Port& downstream, uint32_t now) {
    if (scheduled && int32_t(now-startAt)>=0) {
      drum.command(Set,pending);
      scheduled = false;
      pending = 255;
    }
    if (!scheduled && now-stagedAt>1000) { pending=255; waiting=false; }
    Frame f;
    if (upstream.available() && fromController.push(upstream.read(),now,f))
      request(upstream,downstream,f,now);
    if (downstream.available() && fromNext.push(downstream.read(),now,f)
        && (f.cmd & reply) && f.pos > position) {
      if (f.cmd == (Commit|reply)) {
        if (!waiting || f.seq!=batch || f.pos!=width || f.state!=Ready) return;
        schedule(now);
      }
      send(upstream,f);
    }
  }

  template<class Port>
  void request(Port& upstream, Port& downstream, Frame f, uint32_t now) {
    if (f.cmd & reply) return;
    if (f.cmd==Stop && !f.pos) {
      scheduled=waiting=false;
      pending=255;
      drum.command(Stop);
      send(downstream,f);
      return;
    }
    if (f.cmd==Stage) {
      if (!position || position>f.state || f.state>limit || scheduled) return;
      if (position>=f.pos && position-f.pos<4) {
        pending = (f.value >> (4*(position-f.pos))) & 15;
        batch = f.seq;
        width = f.state;
        stagedAt = now;
        waiting = false;
      }
      if (position<f.state) send(downstream,f);
      return;
    }
    if (f.cmd==Commit) {
      if (!position || f.pos!=position || batch!=f.seq || width!=f.state ||
          pending>9 || scheduled || waiting || drum.state!=Ready) return;
      if (position<width) {
        waiting=true;
        ++f.pos;
        send(downstream,f);
      } else {
        schedule(now);
        send(upstream,{batch,uint8_t(Commit|reply),position,Ready,0});
      }
      return;
    }
    if (f.cmd == Discover) {
      if (!scheduled) { pending=255; waiting=false; }
      position = f.pos;
      if (!position || position > limit+1) { position = 0; return; }
    } else if (f.pos != position || !position) {
      if (position && f.pos > position) send(downstream,f);
      return;
    }
    if (f.cmd==Home || f.cmd==Calibrate || f.cmd==Stop) {
      scheduled=waiting=false;
      pending=255;
    }
    bool accepted = !(scheduled && f.cmd==Set) && drum.command(f.cmd,f.value);
    uint16_t data = drum.digit;
    uint8_t state = accepted ? drum.state : Rejected;
    if (f.cmd == Discover) {
      if (scheduled) state=Moving;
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
