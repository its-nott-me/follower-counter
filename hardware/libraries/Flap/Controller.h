#pragma once
#include <Arduino.h>
#include <stdlib.h>
#include "Flap.h"
#include "Feed.h"
#if defined(ESP8266)
#include <SoftwareSerial.h>
SoftwareSerial chain(4,5);
#elif defined(ESP32)
HardwareSerial chain(2);
#else
#error Select ESP8266 NodeMCU or classic ESP32 Dev Module
#endif

namespace controller {
using namespace flap;
Parser parser;
Frame modules[limit+1] = {};
uint8_t count = 0, seq = 0;
bool verbose = true, confirmed = false;
bool automatic = true;
char desired[33] = {};
uint8_t expected = 0, testStep = 0;
uint32_t stepStarted = 0, verifiedAt = 0;
const char* const states[] = {"ready","seeking","measuring","moving","settling",
                              "missing index","bad period","stopped","rejected","unassigned"};

bool receive(Frame& f, uint8_t cmd) {
  while (chain.available()) {
    if (parser.push(chain.read(),millis(),f) && f.seq == seq &&
        f.cmd == (cmd|reply) && f.pos && f.pos <= limit+1) return true;
  }
  return false;
}

bool scan() {
  send(chain,{++seq,Discover,1,0,0});
  uint32_t start = millis();
  uint8_t found = 0;
  Frame f;
  while (millis()-start < 400) {
    if (receive(f,Discover)) {
      if (f.pos != found+1 || f.pos > limit || (f.state&15) > Stopped) {
        Serial.println("Invalid chain or over 16 digits");
        count = 0;
        return false;
      }
      modules[++found] = f;
    }
    delay(1);
  }
  if (found != count) {
    verbose = true;
    confirmed = false;
  }
  count = found;
  return count > 0;
}

bool issue(uint8_t pos, uint8_t cmd, uint8_t value=0) {
  send(chain,{++seq,cmd,pos,0,value});
  uint32_t start = millis();
  Frame f;
  while (millis()-start < 60u+22u*pos) {
    if (receive(f,cmd) && f.pos == pos) {
      if (f.state != Rejected) return true;
      break;
    }
    delay(1);
  }
  Serial.printf("Position %u rejected or timed out\n",pos);
  return false;
}

bool updateAll(size_t length) {
  ++seq;
  for (uint8_t base=1; base<=count; base+=4) {
    uint16_t packed=0;
    for (int k=0; k<4 && base+k<=count; ++k)
      packed |= digitAt(desired,length,base+k) << (4*k);
    send(chain,{seq,Stage,base,count,packed});
  }
  send(chain,{seq,Commit,1,count,0});
  uint32_t start=millis();
  Frame f;
  while (millis()-start < 100u+22u*count) {
    if (receive(f,Commit) && f.pos==count && f.state==Ready) return true;
    delay(1);
  }
  Serial.println("Commit missing. Checking actual positions before retry.");
  return false;
}

void pattern() {
  // First clear, walk a one from units to the left, check order, carry and wrap.
  memset(desired,'0',expected);
  desired[expected]=0;
  int phase=int(testStep)-expected;
  if (testStep>1 && phase<=1) desired[expected+1-testStep]='1';
  if (phase==2)
    for (int i=0; i<expected; ++i) desired[i]='0'+(i+1)%10;
  if (phase==3) memset(desired+1,'9',expected-1);
  if (phase==4) desired[0]='1';
  if (phase==5) memset(desired,'9',expected);
  stepStarted=millis();
  confirmed=false;
  verbose=true;
  Serial.printf("TEST %u/%u target=%s\n",testStep,expected+6,desired);
}

void input(const char* line) {
  verbose = true;
  if (!strcmp(line,"status")) return;
  bool test = !strncmp(line,"test ",5);
  if (test || !strncmp(line,"width ",6)) {
    const char* arg=line+(test?5:6);
    if (!*arg || strlen(arg)>2 || strspn(arg,"0123456789")!=strlen(arg) ||
        atoi(arg)>limit || (test && atoi(arg)<2)) {
      Serial.println("Use test 2..16 or width 0..16");
      return;
    }
    expected=atoi(arg);
    automatic=false;
    desired[0]=0;
    confirmed=false;
    testStep=test ? 1 : 0;
    if (test) pattern();
    else Serial.printf("Required digits %u (0=automatic)\n",expected);
    return;
  }
#ifdef FLAP_WIFI
  if (!strcmp(line,"auto")) { testStep=0; desired[0]=0; automatic=true; return; }
#endif
  if (!strcmp(line,"home") || !strcmp(line,"cal") || !strcmp(line,"stop")) {
    testStep=0;
    automatic=false;
    desired[0] = 0;
    confirmed = false;
    uint8_t cmd = line[0]=='h' ? Home : line[0]=='c' ? Calibrate : Stop;
    if (cmd==Stop) {
      send(chain,{++seq,Stop,0,0,0});
      Serial.println("Stop broadcast sent. Check status on all digits.");
      return;
    }
    if (!scan()) { Serial.println("No usable chain"); return; }
    for (uint8_t i=1; i<=count; ++i) issue(i,cmd);
    return;
  }
  if (!*line || strspn(line,"0123456789") != strlen(line) || strlen(line)>=sizeof desired) {
    Serial.println("Use digits, test N, width N, status, home, cal or stop");
    return;
  }
  strcpy(desired,line);
  testStep=0;
  automatic=false;
  confirmed = false;
}

void console() {
  static char line[sizeof desired];
  static size_t n = 0;
  while (Serial.available()) {
    char c = Serial.read();
    if (c=='\n' || c=='\r') {
      if (n == sizeof line) Serial.println("Input too long");
      else if (n) { line[n]=0; input(line); }
      n=0;
    } else if (n < sizeof line) line[n++]=c;
  }
}

void refresh() {
  static uint8_t previous[limit+1] = {};
  static uint8_t candidate = 0;
  bool online = scan();
  if (verbose) {
    Serial.printf("Digits online %u\n",count);
    if (expected && expected!=count)
      Serial.printf("Width mismatch: need %u, holding updates\n",expected);
  }
  bool ready = online;
  for (uint8_t i=1; i<=count; ++i) {
    Frame& f = modules[i];
    uint8_t state = f.state&15;
    if (verbose || previous[i]!=f.state)
      Serial.printf("#%u %s digit=%d turn=%u hall=%s\n",i,states[state],
                    state==Ready ? f.state>>4 : -1,unsigned(f.value & ~hallFlag),
                    (f.value & hallFlag) ? "active" : "clear");
    previous[i]=f.state;
    if (state!=Ready) ready=false;
  }
  size_t length = strlen(desired);
  if (online && length>count && verbose)
    Serial.printf("OVERFLOW need=%u available=%u\n",unsigned(length),count);
  verbose=false;
  // Confirm topology on consecutive scans before changing any digit.
  bool stable = candidate==count;
  candidate=count;
  if (testStep && millis()-stepStarted>60000) {
    Serial.printf("TEST FAILED step=%u target=%s online=%u\n",testStep,desired,count);
    input("stop");
    return;
  }
  if (!stable || !ready || !length || length>count || (expected && expected!=count)) {
    confirmed=false;
    return;
  }
  for (uint8_t i=1; i<=count; ++i) {
    int digit = digitAt(desired,length,i);
    if ((modules[i].state>>4)!=digit) {
      confirmed=false;
      updateAll(length);
      return;
    }
  }
  if (!confirmed) {
    Serial.printf("Display verified %s\n",desired);
    confirmed=true;
    verifiedAt=millis();
  } else if (testStep && millis()-verifiedAt>=1500) {
    if (testStep==expected+6) {
      Serial.printf("TEST PASS %u digits, %u patterns\n",expected,testStep);
      testStep=0;
    } else {
      ++testStep;
      pattern();
    }
  }
}
}

void setup() {
  Serial.begin(115200);
#ifdef ESP8266
  chain.begin(flap::baud);
#else
  chain.begin(flap::baud,SERIAL_8N1,16,17);
#endif
  Serial.println("Enter digits, test N, width N, status, home, cal or stop");
#ifdef FLAP_WIFI
  feed::begin();
  Serial.println("Feed enabled. Use auto to resume after manual commands.");
#endif
}

void loop() {
  using namespace controller;
  console();
#ifdef FLAP_WIFI
  if (automatic && feed::poll(count,desired,sizeof desired)) {
    confirmed=false;
    verbose=true;
  }
#endif
  static uint32_t lastScan = 0;
  if (verbose || millis()-lastScan>=1500) {
    refresh();
    lastScan=millis();
  }
  delay(1);
}

