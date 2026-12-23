#include "stair.hpp"

#include <cstdlib>

namespace concrete {
namespace {

struct Built {
  Leg leg;
  Pose end;
};

Built buildLeg(const Pose& start, int before, int rise, int after, int width,
               int headroom) {
  const int length = before + std::abs(rise) * runPerRise + after;
  const Pose level = advanced(start, length);
  const Pose end{level.position + Vec{0, 0, rise}, start.heading};
  const Box flat = ahead(start, length, width, headroom);
  const Box volume{flat.min + Vec{0, 0, std::min(0, rise)},
                   flat.max + Vec{0, 0, std::max(0, rise)}};
  return {{start, before, rise, after, volume}, end};
}

// The threshold you cross on leaving a square landing after turning on it.
Pose leavingLanding(const Pose& p, int width, Turn turn) {
  const Vec corner = turn == Turn::left
                         ? p.position
                         : p.position + (forward(p.heading) + rightOf(p.heading)) * width;
  return {corner, turned(p.heading, static_cast<int>(turn))};
}

}  // namespace

Stair buildStair(const Pose& start, const StairPlan& plan) {
  const int sign = plan.descends ? -1 : 1;
  const int w = plan.width, h = plan.headroom;
  // Doubling back must end level with the first door, so its outer legs match.
  const bool doublesBack = plan.turns[0] == plan.turns[1];
  const int lastRise = doublesBack ? plan.rises[0] : plan.rises[2];

  const Built first = buildLeg(start, 1, sign * plan.rises[0], 0, w, h);
  const Pose second = leavingLanding(first.end, w, plan.turns[0]);
  const Built middle = buildLeg(second, 0, sign * plan.rises[1], 0, w, h);
  const Pose third = leavingLanding(middle.end, w, plan.turns[1]);
  const Built last = buildLeg(third, 0, sign * lastRise, 1, w, h);

  return {w,
          h,
          start,
          last.end,
          {first.leg, middle.leg, last.leg},
          {ahead(first.end, w, w, h), ahead(middle.end, w, w, h)},
          plan.warm};
}

Stair apply(const Transform& t, const Stair& s) {
  const auto moved = [&](const Leg& l) {
    return Leg{apply(t, l.start), l.flatBefore, l.rise, l.flatAfter, apply(t, l.volume)};
  };
  return {s.width,
          s.headroom,
          apply(t, s.start),
          apply(t, s.end),
          {moved(s.legs[0]), moved(s.legs[1]), moved(s.legs[2])},
          {apply(t, s.landings[0]), apply(t, s.landings[1])},
          s.warm};
}

std::array<Box, 5> volumesOf(const Stair& s) {
  return {s.legs[0].volume, s.landings[0], s.legs[1].volume, s.landings[1],
          s.legs[2].volume};
}

int riseOf(const Stair& s) { return s.end.position.z - s.start.position.z; }

int lengthOf(const Leg& l) {
  return l.flatBefore + std::abs(l.rise) * runPerRise + l.flatAfter;
}

Box swapPoint(const Stair& s) {
  const Leg& leg = s.legs[1];
  const int half = lengthOf(leg) / 2;
  const Pose middle{advanced(leg.start, half).position + Vec{0, 0, leg.rise / 2},
                    leg.start.heading};
  return ahead(middle, 0, s.width, s.headroom);
}

}  // namespace concrete
