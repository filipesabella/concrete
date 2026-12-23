#pragma once
// A walk through a dream. The stair you stand on never moves: the space you left is
// dropped and the next one is laid out around it. A Walk is a value; each crossing makes
// a new one.

#include <optional>
#include <vector>

#include "space.hpp"

namespace concrete {

// A place in the world, in centimetres.
struct Point {
  double x = 0, y = 0, z = 0;
};

struct Visited {
  Node node;
  Transform toWorld;  // in modules
};

struct Walk {
  Visited here;
  Space space;  // generated from `here.node`
  std::vector<Visited> behind;
};

Walk beginWalk(Seed dream);
Walk onward(const Walk&, std::size_t exit);
Walk back(const Walk&);  // needs somewhere to go back to

// The next walk if someone at this point has gone past the middle of a stair.
std::optional<Walk> crossed(const Walk&, const Point&);

// Every stair that stands now, in the world. A stair is equal before and after crossing.
std::vector<Stair> stairsAround(const Walk&);

// Where a new arrival stands, just inside the entrance, in the world.
Point entrance(const Walk&);
Heading entranceHeading(const Walk&);

// The exit that previews, tests and the autopilot take.
std::size_t wanderingExit(Seed dream, int step, const Space&);
Walk wander(Seed dream, int steps);

// How far someone is into a stair, in centimetres from its nearer door. 0 outside of them.
double depthInStair(const Walk&, const Point&);

// Points on the floor that lead from the arrival stair to just past the middle of the
// stair beyond an exit. It can go by the top of every flight of steps in the space first.
std::vector<Point> route(const Walk&, std::size_t exit, bool climbing = false);

}  // namespace concrete
