#pragma once
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <deque>
#define ESP32
#define SERIAL_8N1 0

struct HardwareSerial {
  std::deque<uint8_t> bytes;
  HardwareSerial* peer = nullptr;
  HardwareSerial(int = 0) {}
  void begin(int,int=0,int=0,int=0) {}
  bool available() { return !bytes.empty(); }
  int read() { int byte=bytes.front(); bytes.pop_front(); return byte; }
  void write(uint8_t* b,size_t n) {
    if (peer) peer->bytes.insert(peer->bytes.end(),b,b+n);
  }
};
struct Console : HardwareSerial {
  void println(const char*) {}
  void printf(const char*,...) {}
} Serial;

uint32_t millis();
void delay(int ms);
