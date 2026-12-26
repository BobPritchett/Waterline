#pragma once

#include <stdint.h>

// Entirely synthetic. No clock, storage, device or telemetry dependencies.
class Demo {
 public:
  static constexpr uint32_t minute = 60000;
  static constexpr int day = 1440;
  static constexpr int capacity = 7 * day;
  static constexpr int scale = 6000000;  // 0.01 F/minute = one unit/ms
  struct Sample {
    uint8_t air, water[3];
  };
  struct Body {
    int temp, target, rate;
    bool on, jets, jetsOff, air;
    bool therapyHeat;  // Stays enabled after switching back to Filtration.
    int light, original;  // Palette index, or -1 for Off.

    int wholeDegrees() const { return temp / scale; }
    int jetStart() const { return target - 4; }
    bool blower() const { return air && jets; }
    uint32_t until(int goal) const {
      int diff = goal * scale - temp;
      return diff <= 0 ? 0 : (diff + rate - 1) / rate;
    }
  };

  Body body[3]{};
  int defaults[3]={89,104,104};
  int speed = 1;
  uint64_t now = 0;
  int first = 0;
  int last() const { return now / minute; }
  int days() const { return samples ? last() / day - first / day + 1 : 0; }
  const Sample& point(int index) const { return samples[index % capacity]; }
  bool paused(int i) const { return i == 0 && body[1].on; }
  void start(int minuteOfDay, Sample* history);
  void toggle(int i);
  void adjust(int i, int target);
  void jets(int i);
  void air(int i);
  bool advance(uint64_t elapsed);  // Compatibility return value is always false.

 private:
  Sample* samples = nullptr;
  int origin = 0;
  void record(int index);
  void checkJets(int i);
};
