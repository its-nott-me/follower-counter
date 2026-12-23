#pragma once
#include "Flap.h"

namespace flap {
class Drum {
  // Tune for the installed drum. Units are half steps, including gearing.
  static constexpr int minTurn = 1500, maxTurn = 5000, zeroOffset = 0;
  static constexpr uint32_t intervalUs = 2500, settleUs = 60000;
  static constexpr bool reverse = false;
  static_assert(zeroOffset >= 0 && zeroOffset < minTurn/10, "Move magnet closer to zero");
  uint32_t last = 0;
  int phase = 0, travel = 0, location = 0, goal = 0;
  int consecutive = 0;
  bool armed = false, crossing = false;
  uint8_t target = 0;

  void finish(State result) {
    state = result;
    coils = 0;
    if (result != Ready) digit = 255;
  }
  void align() {
    location = 0;
    crossing = false;
    goal = zeroOffset + (target * period + 5)/10;
    state = goal ? Moving : Settling;
  }
public:
  State state = Stopped;
  uint8_t digit = 255, coils = 0;
  int period = 0;

  bool command(uint8_t cmd, unsigned value = 0) {
    if (cmd == Stop) { finish(Stopped); return true; }
    if (cmd == Status || cmd == Discover) return true;
    if (cmd == Home || cmd == Calibrate) {
      if (cmd == Calibrate) period = 0;
      armed = false;
      consecutive = travel = 0;
      target = 0;
      digit = 255;
      state = Seeking;
      return true;
    }
    if (cmd != Set || value > 9 || state != Ready) return false;
    if (digit == value) return true;
    target = value;
    crossing = target < digit;
    goal = zeroOffset + (target * period + 5)/10;
    state = Moving;
    return true;
  }

  void tick(uint32_t now, bool magnet) {
    if (state == Settling) {
      if (now-last >= settleUs) { digit = target; finish(Ready); }
      return;
    }
    if (state != Seeking && state != Measuring && state != Moving) return;
    if (now-last < intervalUs) return;
    last = now;

    // Require three clear samples before accepting three active samples.
    // Starting inside the magnetic field must not establish a false zero.
    bool edge = false;
    if (magnet == armed) {
      if (++consecutive == 3) {
        edge = armed;
        armed = !armed;
        consecutive = 0;
      }
    } else consecutive = 0;

    if (state == Seeking || state == Measuring) {
      if (edge) {
        if (state == Measuring) {
          if (travel < minTurn || travel > maxTurn) return finish(BadPeriod);
          period = travel;
        }
        if (period) { align(); return; }
        state = Measuring;
        travel = 0;
      }
      if (++travel > maxTurn + 8) return finish(NoEdge);
    } else {
      // Re-reference every forward wrap. Never silently pass a lost index.
      const int tolerance = period/25;
      if (edge) {
        if (!crossing || location < period-tolerance) return finish(BadPeriod);
        align();
        return;
      }
      if (crossing && location >= period+tolerance) return finish(NoEdge);
      if (!crossing && location >= goal) { state = Settling; return; }
      ++location;
    }
    static const uint8_t phases[] = {1,3,2,6,4,12,8,9};
    phase = (phase + (reverse ? 7 : 1)) & 7;
    coils = phases[phase];
  }
};
}
