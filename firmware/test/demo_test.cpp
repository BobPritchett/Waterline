// Host test. Link with src/demo.cpp only.
#include "../src/demo.h"
#include <cassert>
#include <cstdio>

int main() {
  static Demo::Sample history[Demo::capacity];
  constexpr auto minute = Demo::minute;
  Demo d;
  d.start(150, history);  // 2:30 AM
  auto& pool = d.body[0];
  auto& spa = d.body[1];
  auto& master = d.body[2];
  assert(d.days() == 4 && d.last() - d.first == 3 * Demo::day);
  assert(d.point(d.last()).water[1] == 94);
  assert(!pool.on && !spa.on && !master.on);
  assert(pool.light == 0 && spa.light == 0 && master.light == 3);
  d.jets(2);
  d.air(2);
  d.adjust(2, 90);
  assert(!master.jets && !master.air && master.target == 104);
  d.toggle(0);
  d.adjust(0, 90);
  d.toggle(1);
  assert(spa.jets);
  d.jets(1);
  d.air(1);
  assert(spa.jets && spa.blower());
  d.toggle(0);
  d.adjust(0, 80);
  d.advance(10 * minute);
  assert(pool.on && pool.target == 90 && d.paused(0) && pool.temp == 86 * Demo::scale);
  assert(master.temp < 95 * Demo::scale);
  d.toggle(2);
  master.light = -1;
  spa.light = 7;
  assert(!d.advance(20 * minute));  // Across 3 AM.
  assert(spa.on && spa.blower() && master.on && master.jets);
  assert(spa.wholeDegrees() == 104 && d.point(d.last()).water[1] == 104);
  assert(d.last() - d.first == 3 * Demo::day + 30);
  d.advance(180 * minute);
  assert(spa.on && spa.blower() && master.on && master.jets);
  assert(master.light == -1 && spa.light == 7);
  d.toggle(1);
  assert(!spa.on && !spa.jets && !spa.air && !spa.blower());
  assert(spa.light == 7 && !d.paused(0) && pool.target == 90 && pool.on);
  d.advance(10 * minute);
  assert(master.on && pool.temp > 86 * Demo::scale);
  d.toggle(0);
  d.toggle(1);
  d.toggle(1);
  assert(!pool.on && pool.target == 89);

  d.start(720, history);
  d.toggle(2);
  d.air(2);
  assert(master.air && !master.blower() && !master.therapyHeat);
  assert(master.jetStart() == 100);
  d.advance(master.until(master.jetStart()) - 1);
  assert(!master.jets && !master.blower());
  d.advance(1);
  assert(master.jets && master.blower() && master.therapyHeat);
  d.jets(2);
  d.advance(20 * minute);
  assert(!master.jets && master.jetsOff && !master.air && !master.blower());
  assert(master.therapyHeat && master.wholeDegrees() == 104);
  d.air(2);
  assert(!master.air); // No automatic jets pending after manual stop.
  d.jets(2);
  assert(!master.blower());
  d.air(2);
  assert(master.blower());
  d.toggle(2);
  assert(!master.on && !master.jets && !master.jetsOff && !master.air && !master.therapyHeat);
  d.toggle(2);
  assert(master.jets && !master.blower());  // Still warm.

  d.start(720, history);
  d.toggle(2);
  d.air(2);
  d.air(2);
  d.jets(2);
  assert(master.jets && !master.blower());
  d.air(2);
  assert(master.blower());
  d.jets(2);
  assert(!master.jets && !master.jetsOff && !master.blower() && !master.air);
  d.air(2);
  assert(master.air && !master.blower()); // Still warming, can explicitly requeue.
  d.adjust(2, 100);
  assert(!master.jets);
  d.adjust(2, 99);
  assert(master.jets && master.blower());
  d.adjust(2, 10);
  assert(master.target == 40 && master.temp > 40 * Demo::scale);
  d.toggle(2);
  assert(master.target == 104 && !master.air);

  d.toggle(0);
  d.adjust(0, 85);
  d.advance(200 * minute);
  assert(pool.wholeDegrees() == 85);
  d.advance(20ULL * Demo::day * minute);
  assert(d.last() - d.first + 1 == Demo::capacity);
  assert(pool.on && pool.target == 85 && d.point(d.first).water[0] == 85);
  assert(d.point(d.first).water[1] == 80 && d.point(d.last()).water[2] == 82);

  d.start(720, nullptr);
  master.temp = 40 * Demo::scale;
  d.toggle(2);
  d.adjust(2, 110);
  assert(master.target == 104 && d.days() == 0);
  d.advance(120 * minute);
  assert(master.on && !master.jets && master.wholeDegrees() < master.target);
  std::puts("Demo tests passed");
}
