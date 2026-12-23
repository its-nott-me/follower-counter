#pragma once
#include <stdint.h>
#include <stddef.h>

namespace flap {
constexpr unsigned baud = 9600;
constexpr uint8_t limit = 16, syncByte = 0xAA, reply = 0x80;
constexpr uint16_t hallFlag = 0x8000;
enum Command : uint8_t { Discover=1, Set, Status, Home, Calibrate, Stop, Stage, Commit };
enum State : uint8_t { Ready, Seeking, Measuring, Moving, Settling, NoEdge,
                       BadPeriod, Stopped, Rejected, Unassigned };
struct Frame {
  uint8_t seq, cmd, pos, state;
  uint16_t value;
};

inline uint8_t crc(const uint8_t* data, size_t n) {
  uint8_t c = 0;
  while (n--) {
    c ^= *data++;
    for (int i=0; i<8; ++i)
      c = (c & 128) ? (c << 1) ^ 7 : c << 1;
  }
  return c;
}

template<class Port> void send(Port& port, Frame f) {
  uint8_t b[] = {syncByte, f.seq, f.cmd, f.pos, f.state,
                 uint8_t(f.value), uint8_t(f.value >> 8), 0};
  b[7] = crc(b,7);
  port.write(b,sizeof b);
}

class Parser {
  uint8_t b[8], used = 0;
  uint32_t last = 0;
public:
  bool push(uint8_t x, uint32_t now, Frame& f) {
    if (now-last > 40) used = 0;
    last = now;
    if (!used && x != syncByte) return false;
    b[used++] = x;
    if (used < sizeof b) return false;
    if (crc(b,7) == b[7]) {
      f = {b[1], b[2], b[3], b[4], uint16_t(b[5] | (b[6]<<8))};
      used = 0;
      return true;
    }
    // Keep a possible start inside a truncated frame.
    do {
      --used;
      for (int i=0; i<used; ++i) b[i] = b[i+1];
    } while (used && b[0] != syncByte);
    return false;
  }
};

inline int digitAt(const char* number, size_t length, unsigned position) {
  return position > length ? 0 : number[length-position]-'0';
}
}
