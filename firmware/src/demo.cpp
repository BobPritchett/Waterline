#include "demo.h"

#include <algorithm>
#include <cmath>

namespace {
constexpr int defaults[] = {89, 104, 104};
constexpr int ambient[] = {78, 80, 82};
constexpr int attached = 1, therapy = 2;
}  // namespace

void Demo::start(int minuteOfDay, Sample* history) {
  speed = 1;
  samples = history;
  origin = 3 * day + minuteOfDay;
  now = uint64_t(origin) * minute;
  const int initial[] = {86, 94, 95}, rates[] = {3, 36, 42};
  for (int i = 0; i < 3; ++i) {
    auto& b = body[i];
    b = {};
    b.target = defaults[i];
    b.temp = initial[i] * scale;
    b.rate = rates[i];
    b.light = b.original = i == therapy ? 3 : 0;  // White, otherwise Blue
  }
  first = origin - 3 * day;
  if (samples) {
    for (int index = first; index <= origin; ++index) record(index);
  }
}

void Demo::record(int index) {
  if (!samples) return;
  first = std::max(first, index - capacity + 1);
  auto& s = samples[index % capacity];
  const float cycle = ((index - origin) % day) * (6.2831853f / day);
  s.air = lroundf(70 + 8 * sinf(cycle));
  if (index < origin) {
    s.water[0] = lroundf(86 + 3 * sinf(cycle));
    s.water[1] = lroundf(94 + 6 * sinf(2 * cycle));
    s.water[2] = lroundf(95 + 7 * sinf(2 * cycle));
  } else {
    for (int i = 0; i < 3; ++i) s.water[i] = body[i].wholeDegrees();
  }
}

void Demo::checkJets(int i) {
  auto& b = body[i];
  if (i == therapy && b.on && !b.jetsOff && b.wholeDegrees() >= b.jetStart())
    b.jets = b.therapyHeat = true;
}

void Demo::toggle(int i) {
  if (paused(i)) return;
  auto& b = body[i];
  b.on = !b.on;
  b.target = defaults[i];
  b.jetsOff = b.air = b.therapyHeat = false;
  b.jets = i == attached && b.on;
  checkJets(i);
}

void Demo::adjust(int i, int target) {
  if (!body[i].on || paused(i)) return;
  body[i].target = std::max(40, std::min(104, target));
  checkJets(i);
}

void Demo::jets(int i) {
  auto& b = body[i];
  if (i != therapy || !b.on) return;
  b.jets = !b.jets;
  if (b.jets) b.therapyHeat = true;
  else b.air = false;
  b.jetsOff = !b.jets && b.wholeDegrees() >= b.jetStart();
}

void Demo::air(int i) {
  auto& b = body[i];
  // Demo flow starts with the jets. Only automatic Therapy can queue Air.
  if (b.on && (b.jets || (i == therapy && !b.jetsOff))) b.air = !b.air;
}

bool Demo::advance(uint64_t elapsed) {
  const uint64_t finish = now + elapsed;
  // After a week all unpaused bodies have settled. Keep only the latest
  // week's samples if the demo was suspended for more than two weeks.
  constexpr uint64_t week = uint64_t(capacity) * minute;
  if (elapsed > 2 * week) {
    advance(week);
    now = finish - week;
  }
  while (now < finish) {
    const uint64_t next = std::min(finish, now + minute - now % minute);
    const int dt = next - now;
    for (int i = 0; i < 3; ++i) {
      auto& b = body[i];
      if (paused(i)) continue;
      const int goal = (b.on ? b.target : ambient[i]) * scale;
      if (b.on && b.temp < goal) b.temp = std::min(goal, b.temp + dt * b.rate);
      else if (b.temp > goal) b.temp = std::max(goal, b.temp - dt * (i ? 4 : 1));
    }
    now = next;
    if (now % minute == 0) record(last());
    checkJets(therapy);
  }
  return false;
}
