#pragma once
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <deque>
#define ESP32
#define SERIAL_8N1 0

uint32_t millis();
struct HardwareSerial {
  std::deque<uint8_t> bytes;
  std::deque<uint32_t> due;
  uint32_t lastBit = 0;
  HardwareSerial* peer = nullptr;
  HardwareSerial(int = 0) {}
  void begin(int,int=0,int=0,int=0) {}
  bool available() { return !bytes.empty() && due.front()<=millis()*24; }
  int read() { int byte=bytes.front(); bytes.pop_front(); due.pop_front(); return byte; }
  void write(uint8_t* b,size_t n) {
    if (!peer) return;
    // One 8N1 byte at 9600 baud takes 25/24 ms.
    if (lastBit<millis()*24) lastBit=millis()*24;
    for (size_t i=0;i<n;i++) {
      lastBit+=25;
      peer->bytes.push_back(b[i]);
      peer->due.push_back(lastBit);
    }
  }
};
struct Console : HardwareSerial {
  void println(const char*) {}
  void printf(const char*,...) {}
} Serial;

uint32_t millis();
void delay(int ms);
