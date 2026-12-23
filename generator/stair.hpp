#pragma once
// Stairs join spaces. Each has three legs and two turns, so from the middle of the
// second leg neither door can be seen: that is where one space is swapped for the next.

#include <array>

#include "grid.hpp"

namespace concrete {

struct Leg {
  Pose start;          // floor threshold where the leg begins
  int flatBefore = 0;  // level modules before the first step
  int rise = 0;        // modules climbed; negative goes down
  int flatAfter = 0;   // level modules after the last step
  Box volume;          // walkable air, floor to ceiling
  friend constexpr bool operator==(const Leg&, const Leg&) = default;
};

struct Stair {
  int width = 1, headroom = 3;
  Pose start, end;  // crossing `end` leads into the next space
  std::array<Leg, 3> legs;
  std::array<Box, 2> landings;
  bool warm = false;  // its light, a promise of what lies beyond
  friend constexpr bool operator==(const Stair&, const Stair&) = default;
};

enum class Turn { left = -1, right = 1 };

struct StairPlan {
  int width = 1, headroom = 3;  // always thin
  bool warm = false;
  std::array<int, 3> rises{1, 1, 1};  // magnitudes
  bool descends = false;
  std::array<Turn, 2> turns{Turn::left, Turn::right};
};

// Steps climb one module over two: 15 cm risers on 30 cm treads.
inline constexpr int runPerRise = 2;

// The gentlest rises that still hide both doors from the middle of the stair.
constexpr int leastOuterRise(int width) { return (width + 1) / 2; }
constexpr int leastMiddleRise(int width) { return width; }

Stair buildStair(const Pose& start, const StairPlan&);
Stair apply(const Transform&, const Stair&);

std::array<Box, 5> volumesOf(const Stair&);
int riseOf(const Stair&);
int lengthOf(const Leg&);
Box swapPoint(const Stair&);

}  // namespace concrete
