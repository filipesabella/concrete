#pragma once
// Where one can stand in a space, and how to walk from one place to another. A place is
// the module of air above a square of floor, so its z is the level of that floor.

#include <vector>

#include "space.hpp"

namespace concrete {

// Every exit can be reached, and nobody who steps off an edge is trapped where they land.
bool everyExitReachable(const Space&);

// The shortest way, one module at a time. A flight of steps counts as one step, from the
// place before it to the place at its top. Empty if there is no way.
std::vector<Vec> placesBetween(const Space&, const Vec& from, const Vec& to);

// Where a flight of steps leads, on its left.
Vec topOf(const Flight&);

// The place just inside a threshold, on its left.
Vec placeAt(const Pose& threshold);

}  // namespace concrete
