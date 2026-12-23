// Walks thousands of spaces and checks what must hold in every one of them.

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <future>
#include <map>
#include <string>
#include <thread>

#include "blocks.hpp"
#include "footing.hpp"
#include "space.hpp"
#include "walk.hpp"

using namespace concrete;

namespace {

using Counts = std::map<std::string, int>;

struct Tally {
  int total = 0, stairs = 0, warmStairs = 0;
  Counts seen, failures;
};

// Dreams are independent, so each thread checks its own share and keeps its own count.
thread_local Counts failures;

void expect(bool ok, const char* rule, const Space& s) {
  if (ok) return;
  if (failures[rule]++ == 0) {
    std::printf("FAIL %s (seed %llx, depth %d, mood %d)\n", rule,
                static_cast<unsigned long long>(s.seed.value), s.journey.depth,
                static_cast<int>(s.journey.mood));
  }
}

bool within(const Box& inner, const Box& outer) {
  return inner.min.x >= outer.min.x && inner.min.y >= outer.min.y &&
         inner.min.z >= outer.min.z && inner.max.x <= outer.max.x &&
         inner.max.y <= outer.max.y && inner.max.z <= outer.max.z;
}

bool anyIntersect(const std::vector<Box>& some, const std::vector<Box>& others) {
  for (const Box& a : some) {
    for (const Box& b : others) {
      if (intersects(a, b)) return true;
    }
  }
  return false;
}

void append(std::vector<Box>& to, const std::vector<Box>& from) {
  to.insert(to.end(), from.begin(), from.end());
}

bool touchesPlan(const Stair& s, double x, double y) {
  for (const Box& v : volumesOf(s)) {
    if (x >= v.min.x && x <= v.max.x && y >= v.min.y && y <= v.max.y) return true;
  }
  return false;
}

// Samples sight lines in plan from the swap point to a door.
bool sees(const Stair& s, const Pose& door) {
  constexpr int across = 8, along = 400;
  const Box from = swapPoint(s);
  const Vec doorEnd = door.position + rightOf(door.heading) * s.width;
  for (int i = 1; i < across; ++i) {
    for (int j = 1; j < across; ++j) {
      const double a = double(i) / across, b = double(j) / across;
      const double x0 = from.min.x + a * (from.max.x - from.min.x);
      const double y0 = from.min.y + a * (from.max.y - from.min.y);
      const double x1 = door.position.x + b * (doorEnd.x - door.position.x);
      const double y1 = door.position.y + b * (doorEnd.y - door.position.y);
      bool clear = true;
      for (int k = 0; k <= along && clear; ++k) {
        const double t = double(k) / along;
        clear = touchesPlan(s, x0 + t * (x1 - x0), y0 + t * (y1 - y0));
      }
      if (clear) return true;
    }
  }
  return false;
}

void checkStair(const Stair& stair, const Space& s) {
  const auto v = volumesOf(stair);
  bool overlaps = false, connected = true;
  for (std::size_t i = 0; i < v.size(); ++i) {
    for (std::size_t j = i + 1; j < v.size(); ++j) {
      // Legs on either side of a landing meet at its corner; the rest need solid wall.
      overlaps |= intersects(j - i <= 2 ? v[i] : inflated(v[i], wallThickness), v[j]);
    }
    if (i > 0) connected &= intersects(inflated(v[i - 1], 1), v[i]);
  }
  expect(!overlaps, "a stair never runs through itself", s);
  expect(connected, "a stair is continuous", s);
  expect(!sees(stair, stair.start) && !sees(stair, stair.end),
         "neither door is visible from the swap point", s);
}

void checkLevels(const Space& s) {
  std::vector<Box> steps;
  for (const Flight& f : s.flights) steps.push_back(solidOf(f));
  expect(s.platforms.empty() == s.flights.empty(), "every level can be climbed to", s);
  for (const Platform& p : s.platforms) {
    expect(within(p.mass, interiorOf(s)), "platforms stand inside", s);
    expect(p.mass.max.z + headroom <= s.size.z, "there is headroom on every level", s);
    expect(!anyIntersect({p.mass}, s.columns) && !anyIntersect({p.mass}, steps),
           "platforms are not inside anything", s);
  }
  for (const Flight& f : s.flights) {
    expect(f.width == 1, "every stair is thin", s);
    expect(within(f.leg.volume, interiorOf(s)), "steps stand inside", s);
    expect(!anyIntersect({f.leg.volume}, s.columns), "steps are not inside columns", s);
    const Vec foot = placeAt(advanced(f.leg.start, -1));
    expect(!placesBetween(s, placeAt(s.entry), foot).empty() &&
               !placesBetween(s, placeAt(s.entry), topOf(f)).empty(),
           "every flight can be climbed", s);
  }
  if (s.gallery) {
    for (const Box& door : doorwaysOf(s)) {
      const Box walkway{{0, 0, 0}, {s.size.x, s.size.y, s.gallery->level}};
      const Box under = without({walkway}, {hallOf(s)}).front();
      expect(!intersects(inflated(door, 1), under) || door.min.z == s.gallery->level,
             "no door opens beneath a gallery", s);
    }
  }
}

void checkOpenAir(const Space& s) {
  const std::vector<Box> stairs = stairVolumesOf(s);
  const Box above{{0, 0, 0}, {s.size.x, s.size.y, 200}};
  expect(!anyIntersect(stairs, {above}), "nothing crosses the open sky", s);
  expect(!anyIntersect(s.openAir->monoliths, stairs), "monoliths stand apart", s);
  expect(!s.openAir->rain || !s.openAir->dawn, "it never rains at dawn", s);
  const auto hanging = std::ranges::count_if(
      s.platforms, [](const Platform& p) { return p.mass.min.z > 0; });
  expect(hanging <= 1, "one shelter from the rain is enough", s);
  for (int h = 0; h < 4; ++h) {
    const auto side = static_cast<Heading>(h);
    expect(wallHeight(s, side) > floorAt(s, side) && wallHeight(s, side) <= s.size.z,
           "walls reach the waist at least", s);
  }
}

Vec twiceMiddle(const Box& b) { return {b.min.x + b.max.x, b.min.y + b.max.y, 0}; }

bool isBetweenColumns(const Space& s, const Box& box) {
  const Vec middle = twiceMiddle(box);
  return std::ranges::any_of(s.columns, [&](const Box& a) {
    return std::ranges::any_of(s.columns, [&](const Box& b) {
      return twiceMiddle(a) + twiceMiddle(b) == middle + middle;
    });
  });
}

void checkBench(const Space& s) {
  const Box& bench = s.feature->box;
  expect(s.feature->kind == Feature::chair && !s.openAir, "benches stand indoors", s);
  expect(s.accent && twiceMiddle(s.accent->source) == twiceMiddle(bench),
         "a lamp hangs over the middle of a bench", s);
  const Box under{bench.min - Vec{0, 0, 1}, {bench.max.x, bench.max.y, bench.min.z}};
  const bool raised = std::ranges::any_of(
      s.platforms, [&](const Platform& p) { return within(under, p.mass); });
  expect(bench.min.z == 0 || raised, "a bench stands on something", s);
}

std::vector<Box> concreteOf(const Blocks& blocks) {
  std::vector<Box> all;
  for (const Block& b : blocks.solid) {
    if (b.finish == Finish::concrete) all.push_back(b.box);
  }
  return all;
}

void checkSphere(const Space& s) {
  const Sphere& sphere = *s.feature->sphere;
  const Box& box = s.feature->box;
  expect(sphere.diameter >= sphereDiameter.low && sphere.diameter <= sphereDiameter.high,
         "spheres are 1.5 to 3 m wide", s);
  expect(sphere.diameter <= sizeOf(box).x * centimetresPerModule &&
             sphere.lift + sphere.diameter <= sizeOf(box).z * centimetresPerModule,
         "spheres fit in their box", s);
  const Box around{box.min - Vec{1, 1, 1}, {box.max.x + 1, box.max.y + 1, 0}};
  const bool overWater =
      std::ranges::any_of(s.pools, [&](const Box& pool) { return within(around, pool); });
  expect((sphere.lift > 0) == overWater, "spheres float over water, and only there", s);
  expect(!sphere.dripping || (overWater && !s.openAir), "only floating spheres drip", s);
  expect(!anyIntersect({s.feature->box}, s.platforms.empty()
                                             ? std::vector<Box>{}
                                             : std::vector{s.platforms.back().mass}),
         "spheres are not inside platforms", s);
  if (!sphere.dripping) return;
  const Ball ball = *blocksOf(s).ball;
  const Box drops{{ball.centre.x - 3, ball.centre.y - 3, ball.centre.z + ball.radius},
                  {ball.centre.x + 3, ball.centre.y + 3, ball.dripping->from}};
  expect(!anyIntersect({drops}, concreteOf(blocksOf(s))), "drops fall freely", s);
  for (const Glow& glow : blocksOf(s).glows) {
    expect(!intersects(drops, glow.box), "no drop falls through a lamp", s);
  }
}

void checkSpace(const Space& s) {
  const Box room = interiorOf(s);
  std::vector<std::array<Box, 5>> stairs;
  if (s.arrival) stairs.push_back(volumesOf(*s.arrival));
  for (const Exit& e : s.exits) stairs.push_back(volumesOf(e.stair));

  expect(!s.exits.empty(), "there is always a way on", s);
  expect(everyExitReachable(s), "every exit can be walked to", s);
  if (s.arrival) {
    expect(advanced(s.arrival->end, wallThickness) == s.entry, "arrival meets entry", s);
  }

  for (std::size_t i = 0; i < stairs.size(); ++i) {
    for (const Box& a : stairs[i]) {
      expect(!intersects(inflated(a, wallThickness), room), "stairs stay outside", s);
      expect(!intersects(a, s.light.source), "the light is not inside a stair", s);
      for (std::size_t j = i + 1; j < stairs.size(); ++j) {
        for (const Box& b : stairs[j]) {
          expect(!intersects(inflated(a, wallThickness), b), "stairs never meet", s);
        }
      }
    }
  }
  for (const Exit& e : s.exits) {
    checkStair(e.stair, s);
    expect(e.stair.width == 1, "every stair is thin", s);
    expect(e.stair.warm == e.journey.happy, "warm stairs lead to happy spaces", s);
    expect(e.stair.headroom <= s.size.z, "doors fit under the ceiling", s);
  }
  if (s.arrival)
    expect(s.arrival->headroom <= s.size.z, "doors fit under the ceiling", s);

  for (const Box& c : s.columns) {
    expect(within(c, room), "columns stand inside", s);
    expect(c.min.x >= clearOfWalls && c.min.y >= clearOfWalls &&
               c.max.x <= s.size.x - clearOfWalls && c.max.y <= s.size.y - clearOfWalls,
           "columns stand well clear of the walls", s);
  }
  for (const Box& p : s.pools) {
    expect(p.min.x >= 0 && p.min.y >= 0 && p.max.x <= s.size.x && p.max.y <= s.size.y,
           "pools lie inside", s);
  }
  expect((s.journey.feature == Feature::none) == !s.feature,
         "a promised feature is always placed", s);
  if (s.feature) {
    expect(within(s.feature->box, room), "features stand inside", s);
    for (const Box& c : s.columns) {
      expect(!intersects(c, s.feature->box), "features are not inside columns", s);
    }
  }
  if (s.accent) expect(s.feature.has_value(), "accents need a feature", s);
  if (s.feature && s.feature->bench) checkBench(s);
  expect((s.journey.feature == Feature::sphere) == (s.feature && s.feature->sphere),
         "spheres are where they were promised", s);
  if (s.feature && s.feature->sphere) checkSphere(s);
  checkLevels(s);
  if (s.openAir) checkOpenAir(s);
}

void checkStep(const Space& from, const Space& to) {
  const Journey &a = from.journey, &b = to.journey;
  expect(!b.happy || (b.mood != Mood::melancholic && b.mood != Mood::uneasy &&
                      b.mood != Mood::violent),
         "gloom is never happy", to);
  expect(!to.openAir || to.openAir->dawn == b.happy, "dawn waits in happy spaces", to);
  expect(b.inARow <= longestRun, "no mood outstays its welcome", to);
  if (b.mood == Mood::violent) {
    expect(a.mood == Mood::uneasy, "violence follows unease", to);
    expect(a.sinceViolent + 1 >= violentGap, "violence is rare", to);
  }
  if (b.feature == Feature::sphere) {
    expect(a.sinceSphere + 1 >= sphereGap && a.feature == Feature::none,
           "spheres are rare", to);
  } else if (b.feature != Feature::none) {
    expect(a.sinceFeature + 1 >= featureGap, "features are rare", to);
  }
  if (b.mood == Mood::sacred) {
    expect(a.sinceSacred + 1 >= sacredGap, "altars are rarer still", to);
  }
}

// The full width of every step, for as high as someone reaches.
std::vector<Box> airOverSteps(const Flight& f) {
  constexpr int riser = 15, tread = 30, reach = 190;
  const Pose start{f.leg.start.position * centimetresPerModule, f.leg.start.heading};
  std::vector<Box> all;
  for (int i = 0; i < f.leg.rise * centimetresPerModule / riser; ++i) {
    const Pose step = advanced(start, i * tread);
    all.push_back(ahead({step.position + Vec{0, 0, (i + 1) * riser}, step.heading}, tread,
                        f.width * centimetresPerModule, reach));
  }
  return all;
}

// Water runs out of a slot that is open to the room and closed at the back and all around.
void checkSlit(const Space& s) {
  const Box water = inCentimetres(*s.fallingWater);
  const Box wall = spanning(water.min, water.max + Vec{water.min.x == 0 ? -45 : 45, 0, 0});
  const std::vector<Box> gaps = without({wall}, concreteOf(blocksOf(s)));
  expect(!gaps.empty() && std::ranges::all_of(gaps, [&](const Box& gap) {
           const Vec size = sizeOf(gap);
           return size.z <= 13 && size.x < 45 && gap.max.z < water.max.z;
         }), "falling water has a slit to come from", s);
}

// The space and its stairs, raised together, must be sealed and must not collide.
void checkBlocks(const Space& s) {
  if (s.fallingWater) checkSlit(s);
  for (const Flight& f : s.flights) {
    expect(!anyIntersect(concreteOf(blocksOf(s)), airOverSteps(f)),
           "nothing hangs over the steps", s);
  }
  std::vector<Stair> stairs;
  if (s.arrival) stairs.push_back(*s.arrival);
  for (const Exit& e : s.exits) stairs.push_back(e.stair);

  const Cavity room = cavityOf(s);
  std::vector<Box> air = room.air, solid = concreteOf(blocksOf(s)), openings;
  expect(!anyIntersect(solid, room.openings), "doorways are open", s);
  std::vector<Box> stairAir;
  for (const Stair& stair : stairs) {
    const Cavity c = cavityOf(stair);
    append(stairAir, c.air);
    append(stairAir, c.openings);
    append(solid, concreteOf(blocksOf(stair)));
  }
  expect(!anyIntersect(concreteOf(blocksOf(s)), stairAir), "a room never blocks a stair",
         s);
  for (std::size_t i = 0; i < solid.size(); ++i) {
    for (std::size_t j = i + 1; j < solid.size(); ++j) {
      expect(!intersects(solid[i], solid[j]), "blocks never overlap", s);
    }
  }
  append(air, room.openings);
  append(air, stairAir);

  // The far door of each stair opens onto a space that is not there yet.
  std::vector<Box> filled = solid;
  append(filled, air);
  append(filled, room.sky);
  for (const Stair& stair : stairs) {
    const Pose& far = s.arrival && stair == *s.arrival ? stair.start : stair.end;
    const int out = s.arrival && stair == *s.arrival ? -1 : 1;
    filled.push_back(inflated(
        inCentimetres(ahead(far, out * wallThickness, stair.width, stair.headroom)), 1));
  }
  std::vector<Box> skin;
  for (const Box& a : air) skin.push_back(inflated(a, 1));
  expect(without(skin, filled).empty(), "no gap lets the void in", s);
}

// Walks along the route in short steps, as someone would, until a space changes.
std::optional<Walk> walkThrough(const Walk& walk, std::size_t exit) {
  constexpr double stride = 20, waist = 90;
  const std::vector<Point> points = route(walk, exit);
  for (std::size_t i = 1; i < points.size(); ++i) {
    const Point a = points[i - 1], b = points[i];
    const double length = std::hypot(b.x - a.x, b.y - a.y, b.z - a.z);
    const int strides = static_cast<int>(length / stride) + 1;
    for (int k = 1; k <= strides; ++k) {
      const double t = double(k) / strides;
      const Point at{a.x + t * (b.x - a.x), a.y + t * (b.y - a.y),
                     a.z + t * (b.z - a.z) + waist};
      if (auto next = crossed(walk, at)) return next;
    }
  }
  return std::nullopt;
}

bool stands(const Walk& walk, const Stair& stair) {
  const auto all = stairsAround(walk);
  return std::ranges::find(all, stair) != all.end();
}

void checkWalk(Seed dream, int steps) {
  Walk walk = beginWalk(dream);
  for (int step = 0; step < steps; ++step) {
    const std::size_t exit = wanderingExit(dream, step, walk.space);
    const Stair taken = apply(walk.here.toWorld, walk.space.exits[exit].stair);
    const auto next = walkThrough(walk, exit);
    expect(next.has_value(), "walking to an exit leads on", walk.space);
    if (!next) return;
    expect(next->space == generate(follow(walk.space, exit)), "the right space follows",
           walk.space);
    expect(stands(*next, taken), "the stair underfoot stays put", walk.space);

    const auto bottom = taken.landings[0];
    const Point turnedBack{(bottom.min.x + bottom.max.x) * 45.0,
                           (bottom.min.y + bottom.max.y) * 45.0,
                           bottom.min.z * 90.0 + 90};
    const auto returned = crossed(*next, turnedBack);
    expect(returned && returned->space == walk.space &&
               returned->behind.size() == walk.behind.size() &&
               stairsAround(*returned) == stairsAround(walk),
           "going back finds the same space in the same place", walk.space);
    walk = *next;
  }
}

constexpr int dreams = 400, steps = 60;

void checkDream(Seed seed, Tally& tally) {
  constexpr std::array moods{"quiet",  "melancholic", "vast",
                             "sacred", "uneasy",      "violent"};
  constexpr std::array lights{"edge glow", "skylight", "dawn window", "fixture",
                              "open sky"};
  Counts& seen = tally.seen;
  Node node = beginDream(seed);
  Space space = generate(node);
  for (int step = 0; step < steps; ++step) {
    checkSpace(space);
    checkBlocks(space);
    expect(generate(node) == space, "the same node is always the same space", space);
    ++tally.total;
    ++seen[std::string("mood: ") + moods[static_cast<std::size_t>(space.journey.mood)]];
    ++seen[std::string("light: ") + lights[static_cast<std::size_t>(space.light.kind)]];
    ++seen["exits: " + std::to_string(space.exits.size())];
    for (const Exit& e : space.exits) {
      ++tally.stairs;
      tally.warmStairs += e.stair.warm;
    }
    if (space.openAir && space.openAir->dawn) ++seen["has: dawn"];
    if (space.openAir && space.openAir->rain) ++seen["has: rain"];
    if (space.feature && space.feature->kind == Feature::chair) {
      ++seen[space.feature->bench ? "has: bench" : "has: chair"];
    }
    if (space.feature && space.feature->bench && space.columns.size() > 1) {
      const Box& bench = space.feature->box;
      ++seen[bench.min.z > 0                   ? "bench: raised, near columns"
             : isBetweenColumns(space, bench) ? "bench: between columns"
                                               : "bench: away from columns"];
    }
    if (space.feature && space.feature->sphere) {
      const Sphere& sphere = *space.feature->sphere;
      ++seen[sphere.dripping   ? "sphere: dripping"
             : sphere.lift > 0 ? "sphere: floating"
                               : "sphere: standing"];
    }
    if (space.feature) ++seen["has: feature"];
    if (!space.pools.empty()) ++seen["has: water"];
    if (space.fallingWater) ++seen["has: falling water"];
    if (!space.columns.empty()) ++seen["has: columns"];
    if (space.gallery) ++seen["has: gallery"];
    if (!space.platforms.empty()) ++seen["has: levels"];

    node = follow(space, wanderingExit(seed, step, space));
    const Space next = generate(node);
    checkStep(space, next);
    space = next;
  }
  checkWalk(seed, steps);
}

// Every `stride`th dream, starting from `first`.
Tally checkShare(int first, int stride) {
  Tally tally;
  for (int dream = first; dream < dreams; dream += stride) {
    checkDream({static_cast<std::uint64_t>(dream)}, tally);
  }
  tally.failures = failures;
  return tally;
}

void addTo(Counts& all, const Counts& some) {
  for (const auto& [what, count] : some) all[what] += count;
}

}  // namespace

int main() {
  // Half the machine, so that it stays usable meanwhile.
  const int threads =
      std::max(1, static_cast<int>(std::thread::hardware_concurrency()) / 2);
  std::vector<std::future<Tally>> shares;
  for (int i = 0; i < threads; ++i) {
    shares.push_back(std::async(std::launch::async, checkShare, i, threads));
  }
  Tally all;
  for (auto& share : shares) {
    const Tally tally = share.get();
    all.total += tally.total;
    all.stairs += tally.stairs;
    all.warmStairs += tally.warmStairs;
    addTo(all.seen, tally.seen);
    addTo(all.failures, tally.failures);
  }

  std::printf("%d spaces\n", all.total);
  for (const auto& [what, count] : all.seen) {
    std::printf("  %-22s %5.1f%%\n", what.c_str(), 100.0 * count / all.total);
  }
  const double warm = 100.0 * all.warmStairs / all.stairs;
  std::printf("  %-22s %5.1f%% of %d\n", "warm stairs", warm, all.stairs);
  if (warm < 12 || warm > 18) ++all.failures["about 15% of the stairs are warm"];
  for (const auto& [rule, count] : all.failures) {
    std::printf("%d failures: %s\n", count, rule.c_str());
  }
  std::puts(all.failures.empty() ? "all rules hold" : "FAILED");
  return all.failures.empty() ? 0 : 1;
}
