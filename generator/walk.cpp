#include "walk.hpp"

#include <algorithm>
#include <cmath>
#include <cstdlib>

#include "blocks.hpp"
#include "footing.hpp"

namespace concrete {
namespace {

constexpr double module = centimetresPerModule;

Walk arrivedAt(const Visited& here, std::vector<Visited> behind) {
  return {here, generate(here.node), std::move(behind)};
}

bool contains(const Box& b, const Point& p) {
  return p.x >= b.min.x * module && p.x < b.max.x * module && p.y >= b.min.y * module &&
         p.y < b.max.y * module && p.z >= b.min.z * module && p.z < b.max.z * module;
}

double alongLeg(const Leg& leg, const Point& p) {
  const Vec way = forward(leg.start.heading), from = leg.start.position;
  return (p.x - from.x * module) * way.x + (p.y - from.y * module) * way.y;
}

enum class Half { neither, first, second };

// Standing exactly in the middle counts as neither, so nobody can hover between spaces.
Half halfOf(const Stair& s, const Point& p) {
  constexpr double margin = 5;
  const auto volumes = volumesOf(s);
  if (contains(volumes[2], p)) {
    const double past = alongLeg(s.legs[1], p) - lengthOf(s.legs[1]) * module / 2;
    return past > margin ? Half::second : past < -margin ? Half::first : Half::neither;
  }
  if (contains(volumes[0], p) || contains(volumes[1], p)) return Half::first;
  if (contains(volumes[3], p) || contains(volumes[4], p)) return Half::second;
  return Half::neither;
}

Point floorCentre(const Box& b) {
  return {(b.min.x + b.max.x) * module / 2, (b.min.y + b.max.y) * module / 2,
          b.min.z * module};
}

Point middleOf(const Pose& threshold, int width) {
  const Vec far = threshold.position + rightOf(threshold.heading) * width;
  return floorCentre(spanning(threshold.position, far));
}

}  // namespace

Walk beginWalk(Seed dream) { return arrivedAt({beginDream(dream), {}}, {}); }

Walk onward(const Walk& w, std::size_t exit) {
  const Node next = follow(w.space, exit);
  const Space space = generate(next);
  // Lay the next space so that its arrival stair is the very stair we stand on.
  const Pose stairEnd = apply(w.here.toWorld, next.arrival->end);
  std::vector<Visited> behind = w.behind;
  behind.push_back(w.here);
  return {{next, mapping(space.arrival->end, stairEnd)}, space, std::move(behind)};
}

Walk back(const Walk& w) {
  return arrivedAt(w.behind.back(), {w.behind.begin(), w.behind.end() - 1});
}

std::optional<Walk> crossed(const Walk& w, const Point& p) {
  const auto inWorld = [&](const Stair& s) { return apply(w.here.toWorld, s); };
  if (w.space.arrival && !w.behind.empty() &&
      halfOf(inWorld(*w.space.arrival), p) == Half::first) {
    return back(w);
  }
  for (std::size_t i = 0; i < w.space.exits.size(); ++i) {
    if (halfOf(inWorld(w.space.exits[i].stair), p) == Half::second) return onward(w, i);
  }
  return std::nullopt;
}

std::vector<Stair> stairsAround(const Walk& w) {
  std::vector<Stair> all;
  if (w.space.arrival) all.push_back(apply(w.here.toWorld, *w.space.arrival));
  for (const Exit& e : w.space.exits) all.push_back(apply(w.here.toWorld, e.stair));
  return all;
}

double depthInStair(const Walk& w, const Point& p) {
  const auto from = [&](const Pose& door, int width) {
    const Point at = middleOf(door, width);
    return std::hypot(p.x - at.x, p.y - at.y);
  };
  for (const Stair& s : stairsAround(w)) {
    if (std::ranges::any_of(volumesOf(s), [&](const Box& b) { return contains(b, p); })) {
      return std::min(from(s.start, s.width), from(s.end, s.width));
    }
  }
  return 0;
}

Point entrance(const Walk& w) {
  const int width = w.space.arrival ? w.space.arrival->width : 2;
  return middleOf(apply(w.here.toWorld, advanced(w.space.entry, 1)), width);
}

Heading entranceHeading(const Walk& w) {
  return apply(w.here.toWorld, w.space.entry).heading;
}

std::size_t wanderingExit(Seed dream, int step, const Space& s) {
  const int last = static_cast<int>(s.exits.size()) - 1;
  return static_cast<std::size_t>(between(dream / "walk" / step, {0, last}));
}

Walk wander(Seed dream, int steps) {
  Walk walk = beginWalk(dream);
  for (int i = 0; i < steps; ++i)
    walk = onward(walk, wanderingExit(dream, i, walk.space));
  return walk;
}

std::vector<Point> route(const Walk& w, std::size_t exit, bool climbing) {
  const Transform& t = w.here.toWorld;
  const Stair out = apply(t, w.space.exits[exit].stair);
  const Pose door = advanced(w.space.exits[exit].stair.start, -wallThickness);
  std::vector<Point> points;
  if (w.space.arrival) {
    const Stair in = apply(t, *w.space.arrival);
    points = {floorCentre(in.landings[1]), middleOf(in.end, in.width)};
  }
  points.push_back(entrance(w));

  std::vector<Vec> stops{placeAt(w.space.entry)};
  if (climbing) {
    for (const Flight& flight : w.space.flights) stops.push_back(topOf(flight));
  }
  stops.push_back(placeAt(advanced(door, -1)));
  for (std::size_t i = 1; i < stops.size(); ++i) {
    for (const Vec& place : placesBetween(w.space, stops[i - 1], stops[i])) {
      points.push_back(floorCentre(apply(t, Box{place, place + Vec{1, 1, 1}})));
    }
  }
  points.push_back(middleOf(apply(t, advanced(door, -1)), out.width));
  points.push_back(middleOf(out.start, out.width));
  points.push_back(floorCentre(out.landings[0]));

  constexpr int pastMiddle = 1;
  const Leg& leg = out.legs[1];
  const Pose middle = advanced(leg.start, lengthOf(leg) / 2 + pastMiddle);
  points.push_back(
      middleOf({middle.position + Vec{0, 0, leg.rise / 2}, middle.heading}, out.width));
  return points;
}

}  // namespace concrete
