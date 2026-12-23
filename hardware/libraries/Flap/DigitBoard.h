#pragma once
#include <Arduino.h>
#include "Node.h"

namespace digitBoard {
using namespace flap;
HardwareSerial upstream(PA10, PA9), downstream(PA3, PA2); // RX, TX
Node module;
Drum& drum = module.drum;
constexpr uint32_t pins[] = {PA0, PA1, PA4, PA5};

}

void setup() {
  using namespace digitBoard;
  for (auto p : pins) { pinMode(p,OUTPUT); digitalWrite(p,LOW); }
  pinMode(PB0,INPUT_PULLUP);
  pinMode(PC13,OUTPUT);
  upstream.begin(baud);
  downstream.begin(baud);
  drum.command(Calibrate);
}

void loop() {
  using namespace digitBoard;
  module.hallActive = digitalRead(PB0)==LOW;
  module.service(upstream,downstream,millis());
  drum.tick(micros(),module.hallActive);
  static uint8_t previous = 0;
  if (drum.coils != previous) {
    for (int i=0; i<4; ++i) digitalWrite(pins[i],(drum.coils>>i)&1);
    previous = drum.coils;
  }
  digitalWrite(PC13,drum.state == Ready ? LOW :
                    (millis()/(drum.state >= NoEdge ? 100 : 500))%2);
}


