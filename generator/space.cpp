#include "space.hpp"

#include <algorithm>
#include <span>

#include "footing.hpp"

namespace concrete {
namespace {

using Boxes = std::vector<Box>;

// ---- What each mood looks and sounds like -------------------------------------------

struct Profile {
  Range halfWidth, halfDepth, height;  // halves keep plans even, so they can be symmetric
  std::array<int, 3> colonnade;        // weights: none, two rows, grid
  std::array<int, 3> columnSize;       // weights: 2, 4, 6 modules
  Range halfGap;                       // clear distance between columns
  int poolChance;
  std::array<int, 4> light;  // weights: edge glow, skylight, dawn window, fixture
  Range strength;
  Range humHertz, humLevel;
  Range thumpSeconds;
  // The stair that leads here.
  Range extraRise;
  int descendChance;
  // Percent. Levels only ever appear where the ceiling is high enough.
  int openAirChance, galleryChance, lookoutChance;
  int largeChance;  // percent; a large space is twice the usual size
};

constexpr std::array<Profile, moodCount> profiles{{
    // quiet
    {{6, 9},
     {7, 13},
     {8, 14},
     {40, 30, 30},
     {1, 0, 0},
     {1, 2},
     55,
     {40, 25, 25, 10},
     {25, 45},
     {48, 60},
     {10, 25},
     {0, 0},
     {0, 2},
     50,
     20,
     35,
     20,
     35},
    // melancholic
    {{7, 13},
     {9, 18},
     {12, 22},
     {15, 35, 50},
     {3, 1, 0},
     {2, 3},
     82,
     {30, 20, 40, 10},
     {15, 35},
     {42, 54},
     {15, 30},
     {0, 0},
     {0, 3},
     60,
     25,
     40,
     30,
     35},
    // vast
    {{14, 24},
     {18, 35},
     {22, 40},
     {15, 35, 50},
     {0, 2, 1},
     {4, 6},
     78,
     {30, 40, 30, 0},
     {20, 50},
     {30, 40},
     {25, 45},
     {0, 0},
     {1, 4},
     50,
     45,
     55,
     40,
     0},
    // sacred
    {{8, 11},
     {12, 20},
     {16, 28},
     {0, 100, 0},
     {2, 1, 0},
     {2, 3},
     50,
     {25, 60, 15, 0},
     {35, 60},
     {54, 72},
     {20, 35},
     {0, 0},
     {0, 2},
     25,
     20,
     35,
     0,
     35},
    // uneasy
    {{3, 5},
     {7, 15},
     {3, 5},
     {50, 0, 50},
     {1, 0, 0},
     {1, 2},
     20,
     {55, 0, 0, 45},
     {5, 18},
     {36, 44},
     {35, 55},
     {20, 45},
     {1, 4},
     85,
     0,
     0,
     0,
     35},
    // violent
    {{6, 10},
     {6, 10},
     {24, 36},
     {30, 0, 70},
     {1, 2, 0},
     {1, 2},
     15,
     {30, 20, 0, 50},
     {8, 25},
     {26, 34},
     {60, 90},
     {3, 8},
     {2, 5},
     90,
     15,
     45,
     45,
     35},
}};

const Profile& profileOf(Mood m) { return profiles[static_cast<std::size_t>(m)]; }

// Twice as long, wide and high, with columns twice as far apart. A low ceiling stays low,
// and nothing rises above the highest of the vast spaces.
Profile enlarged(Profile p) {
  constexpr int lowCeiling = 5, highest = 40;
  const auto twice = [](Range r) { return Range{2 * r.low, 2 * r.high}; };
  p.halfWidth = twice(p.halfWidth);
  p.halfDepth = twice(p.halfDepth);
  p.halfGap = twice(p.halfGap);
  if (p.height.high > lowCeiling) {
    p.height = {std::min(2 * p.height.low, highest), std::min(2 * p.height.high, highest)};
  }
  return p;
}

// Daylight, more often than not from an open sky.
Profile brightened(Profile p) {
  p.openAirChance = 60;
  p.light = {0, 55, 45, 0};
  p.poolChance = std::max(p.poolChance, 65);
  return p;
}

// ---- Small helpers ------------------------------------------------------------------

bool hitsAny(const Box& box, std::span<const Box> others) {
  return std::ranges::any_of(others, [&](const Box& o) { return intersects(box, o); });
}

void append(Boxes& to, std::span<const Box> from) {
  to.insert(to.end(), from.begin(), from.end());
}

Box withHeight(const Box& b, int low, int high) {
  return {{b.min.x, b.min.y, low}, {b.max.x, b.max.y, high}};
}

// Floor that must stay empty so that every door can be walked through.
Boxes doorClearances(const Space& s) {
  constexpr int depth = 2;
  Boxes all{ahead(s.entry, depth, stairWidth, s.size.z)};
  for (const Exit& e : s.exits) {
    const Pose inner = advanced(e.stair.start, -wallThickness - depth);
    all.push_back(ahead(inner, depth, e.stair.width, s.size.z));
  }
  return all;
}

bool alongX(Heading side) { return side == Heading::north || side == Heading::south; }

// Everything raised above the floor, with the floor one needs to step on and off.
Boxes raisedIn(const Space& s) {
  constexpr int stepOff = 2;
  Boxes all;
  for (const Platform& p : s.platforms) all.push_back(p.mass);
  for (const Flight& f : s.flights) {
    all.push_back(f.leg.volume);
    all.push_back(ahead(advanced(f.leg.start, -stepOff), stepOff, f.width, headroom));
  }
  return all;
}

// The threshold on the left of a box, with the box ahead of it.
Pose facingInto(const Box& b, Heading h) {
  switch (h) {
    case Heading::north:
      return {b.min, h};
    case Heading::east:
      return {{b.min.x, b.max.y, b.min.z}, h};
    case Heading::south:
      return {{b.max.x, b.max.y, b.min.z}, h};
    case Heading::west:
      return {{b.max.x, b.min.y, b.min.z}, h};
  }
  return {};
}

// A vertical slab on the inner face of a wall, given positions along that wall.
struct Wall {
  Heading side;
  int length;
};

Wall wallOf(const Vec& size, Heading side) {
  return {side, alongX(side) ? size.x : size.y};
}

// `thickness` grows into the room; a negative one grows outwards through the wall.
Box onWall(const Vec& size, Heading side, Range along, Range up, int thickness) {
  switch (side) {
    case Heading::north:
      return spanning({along.low, size.y, up.low},
                      {along.high, size.y - thickness, up.high});
    case Heading::south:
      return spanning({along.low, 0, up.low}, {along.high, thickness, up.high});
    case Heading::east:
      return spanning({size.x, along.low, up.low},
                      {size.x - thickness, along.high, up.high});
    case Heading::west:
      return spanning({0, along.low, up.low}, {thickness, along.high, up.high});
  }
  return {};
}

// ---- Proportions --------------------------------------------------------------------

enum class Colonnade { none, twoRows, grid };

// What a space is going to hold, as far as its proportions depend on it.
struct Intent {
  Colonnade colonnade = Colonnade::none;
  bool openAir = false, lookout = false;
  std::optional<Gallery> gallery;
};

Vec chooseSize(const Profile& p, Seed seed) {
  return {2 * between(seed / "width", p.halfWidth),
          2 * between(seed / "depth", p.halfDepth), between(seed / "height", p.height)};
}

std::optional<Gallery> chooseGallery(const Profile& p, int height, Seed seed) {
  constexpr int leastHeight = 10, leastAbove = 5;
  if (height < leastHeight || !chance(seed / "present", p.galleryChance)) return {};
  return Gallery{static_cast<Heading>(between(seed / "side", {0, 3})),
                 height >= 20 ? 6 : 4,
                 between(seed / "level", {3, std::min(5, height - leastAbove)})};
}

Intent intentOf(const Profile& p, const Vec& size, Feature feature, Seed seed) {
  constexpr int leastLookoutHeight = 9;
  return {
      .colonnade = static_cast<Colonnade>(weighted(seed / "colonnade", p.colonnade)),
      .openAir =
          feature != Feature::painting && chance(seed / "open-air", p.openAirChance),
      .lookout =
          size.z >= leastLookoutHeight && chance(seed / "lookout", p.lookoutChance),
      .gallery = chooseGallery(p, size.z, seed / "gallery"),
  };
}

// Whatever stands on the floor gets room to breathe, and a gallery never takes any away.
Vec madeRoomFor(const Intent& intent, Feature feature, Vec size) {
  constexpr int breathing = 8;
  const bool holdsSomething = intent.colonnade != Colonnade::none || intent.lookout ||
                              feature == Feature::chair || feature == Feature::altar ||
                              feature == Feature::sphere;
  if (holdsSomething) size = size + Vec{breathing, breathing, 0};
  if (!intent.gallery) return size;
  const int depth = intent.gallery->depth;
  return size + (alongX(intent.gallery->side) ? Vec{0, depth, 0} : Vec{depth, 0, 0});
}

// ---- Exits --------------------------------------------------------------------------

StairPlan planStair(const Profile& destination, bool warm, int heightAbove, Seed seed) {
  const auto rise = [&](const char* leg, int least) {
    return least + between(seed / leg, destination.extraRise);
  };
  const auto turn = [&](const char* corner) {
    return chance(seed / corner, 50) ? Turn::left : Turn::right;
  };
  return {.width = stairWidth,
          .headroom = std::min({heightAbove, destination.height.low, headroom}),
          .warm = warm,
          .rises = {rise("first", leastOuterRise(stairWidth)),
                    rise("middle", leastMiddleRise(stairWidth)),
                    rise("last", leastOuterRise(stairWidth))},
          .descends = chance(seed / "descends", destination.descendChance),
          .turns = {turn("first-turn"), turn("second-turn")}};
}

// The outer face of a wall, `along` modules from its west or south end.
Pose exitThrough(const Space& s, Heading side, int along, int width) {
  const int level = floorAt(s, side);
  switch (side) {
    case Heading::east:
      return {{s.size.x + wallThickness, along + width, level}, side};
    case Heading::west:
      return {{-wallThickness, along, level}, side};
    default:
      return {{along, s.size.y + wallThickness, level}, Heading::north};
  }
}

// Where along a wall a door may start, so that it never opens beneath a gallery.
Range doorRange(const Space& s, Heading side, int width) {
  const Box hall = hallOf(s);
  return alongX(side) ? Range{hall.min.x + 1, hall.max.x - width - 1}
                      : Range{hall.min.y + 1, hall.max.y - width - 1};
}

int middleOf(const Range& r) { return (r.low + r.high) / 2; }

Exit placeExit(const Space& s, Seed seed, Heading side) {
  const Journey destination = nextJourney(s.journey, seed / "journey");
  const StairPlan plan = planStair(profileOf(destination.mood), destination.happy,
                                   s.size.z - floorAt(s, side), seed / "stair");
  const Range range = doorRange(s, side, plan.width);
  const int along =
      chance(seed / "centred", 40) ? middleOf(range) : between(seed / "along", range);
  return {buildStair(exitThrough(s, side, along, plan.width), plan), seed, destination};
}

// Solid concrete must remain between a stair and everything else.
bool standsClear(const Exit& exit, const Space& s) {
  Boxes others = stairVolumesOf(s);
  // Nothing may cross the open sky above a space either.
  constexpr int sky = 200;
  others.push_back(withHeight(interiorOf(s), 0, s.openAir ? sky : s.size.z));
  return std::ranges::none_of(volumesOf(exit.stair), [&](const Box& v) {
    return hitsAny(inflated(v, wallThickness), others);
  });
}

std::vector<Exit> chooseExits(Space s, Seed seed) {
  constexpr int attempts = 12;
  constexpr std::array sides{Heading::north, Heading::east, Heading::west};
  const auto order = shuffled(seed / "sides", sides);
  const int wanted =
      1 + static_cast<int>(weighted(seed / "count", std::array{45, 40, 15}));

  for (int i = 0; i < wanted; ++i) {
    const auto found = firstOf(attempts, [&](int attempt) -> std::optional<Exit> {
      const Exit exit =
          placeExit(s, seed / i / attempt, order[static_cast<std::size_t>(i)]);
      return standsClear(exit, s) ? std::optional{exit} : std::nullopt;
    });
    if (found) s.exits.push_back(*found);
  }
  // The arrival stair always lies south, so a lone north exit cannot collide with it.
  if (s.exits.empty()) s.exits.push_back(placeExit(s, seed / "fallback", Heading::north));
  return s.exits;
}

// ---- Levels -------------------------------------------------------------------------

// Steps that arrive at `top`, the threshold of something raised.
Flight climbingTo(const Pose& top, int rise) {
  const Pose level = advanced(top, -rise * runPerRise);
  const Pose start{level.position - Vec{0, 0, rise}, top.heading};
  const Box volume = ahead(start, rise * runPerRise, stairWidth, rise + headroom);
  return {{start, 0, rise, 0, volume}, stairWidth};
}

// Room to step on, inside the walls and out of the way of doors and other steps.
bool fits(const Space& s, const Flight& flight, std::span<const Box> taken) {
  const Box foot = ahead(advanced(flight.leg.start, -2), 2, flight.width, headroom);
  const Box hall = hallOf(s);
  const auto inside = [&](const Box& b) {
    return b.min.x >= hall.min.x && b.min.y >= hall.min.y && b.max.x <= hall.max.x &&
           b.max.y <= hall.max.y;
  };
  return inside(foot) && inside(flight.leg.volume) &&
         !hitsAny(flight.leg.volume, taken) && !hitsAny(foot, raisedIn(s));
}

// The edge of the gallery as a threshold, `along` modules from its left end.
Pose galleryEdge(const Space& s, int along) {
  const Gallery& g = *s.gallery;
  const Box hall = hallOf(s);
  const Pose floor = facingInto(hall, g.side);
  const int across = alongX(g.side) ? sizeOf(hall).y : sizeOf(hall).x;
  return {advanced(floor, across).position + rightOf(g.side) * along + Vec{0, 0, g.level},
          g.side};
}

// Straight up to the edge, wherever there is a place for it.
Space withStraightFlight(Space s, Seed seed) {
  const int length = wallOf(sizeOf(hallOf(s)), s.gallery->side).length;
  const int places = length - stairWidth + 1;
  const int first = between(seed / "along", {0, places - 1});
  const Boxes taken = doorClearances(s);
  const auto at = [&](int along) -> std::optional<Flight> {
    const Flight f = climbingTo(galleryEdge(s, along), s.gallery->level);
    return fits(s, f, taken) ? std::optional{f} : std::nullopt;
  };
  const auto any = firstOf(places, [&](int i) { return at((first + i) % places); });
  if (!any) return s;
  s.flights.push_back(*any);

  // Sometimes a twin on the other side of the hall.
  const int mirrored = length - stairWidth - [&] {
    const Vec from = any->leg.start.position - galleryEdge(s, 0).position;
    const Vec right = rightOf(s.gallery->side);
    return from.x * right.x + from.y * right.y;
  }();
  if (chance(seed / "twin", 35)) {
    if (const auto twin = at(mirrored)) s.flights.push_back(*twin);
  }
  return s;
}

// Alongside the gallery, up to a landing that leads across to it. They stand a little apart,
// or the parapet would hang over the steps.
std::optional<Space> withSideFlight(Space s, Seed seed) {
  constexpr int apart = 1;
  const int level = s.gallery->level;
  const int length = wallOf(sizeOf(hallOf(s)), s.gallery->side).length;
  const bool rightwards = chance(seed / "rightwards", 50);
  const Boxes taken = doorClearances(s);
  return firstOf(12, [&](int i) -> std::optional<Space> {
    const int along = between(seed / i, {0, length - stairWidth});
    const Pose edge = galleryEdge(s, along);
    const Box landing = ahead({edge.position - Vec{0, 0, level}, edge.heading},
                              -apart - stairWidth, stairWidth, level);
    const Heading climbing = turned(edge.heading, rightwards ? 1 : -1);
    // The gallery is on the left of someone who climbs rightwards.
    const Vec aside = rightOf(climbing) * (rightwards ? apart : 0);
    const Vec corner = facingInto(landing, climbing).position;
    const Flight flight = climbingTo({corner + aside + Vec{0, 0, level}, climbing}, level);
    if (!fits(s, flight, taken) || hitsAny(landing, taken)) return std::nullopt;
    Space with = s;
    with.platforms.push_back({landing, true});
    with.flights.push_back(flight);
    return with;
  });
}

Space withGallery(Space s, Seed seed) {
  if (!s.gallery) return s;
  const Gallery& g = *s.gallery;
  constexpr int slab = 1;
  const bool hangs = g.level >= headroom + slab && chance(seed / "hangs", 70);
  s.platforms.push_back({onWall(s.size, g.side, {0, wallOf(s.size, g.side).length},
                                {hangs ? g.level - slab : 0, g.level}, g.depth),
                         true});
  if (chance(seed / "sideways", 45)) {
    if (const auto with = withSideFlight(s, seed / "side")) return *with;
  }
  return withStraightFlight(s, seed / "straight");
}

// A block in the middle of nowhere, with thin steps up to one side of it.
struct Mound {
  Vec top;  // its width across the steps, its depth along them, and its height
  std::vector<int> steps;  // where each flight stands, from the left of that side
};

std::optional<Space> withMound(const Space& s, const Mound& m, const Vec& corner,
                               Heading heading, int margin) {
  const int run = m.top.z * runPerRise;
  const Vec size = alongX(heading) ? Vec{m.top.x, m.top.y + run, m.top.z}
                                   : Vec{m.top.y + run, m.top.x, m.top.z};
  const Box footprint{corner, corner + size};
  const Box hall = hallOf(s);
  if (corner.x < hall.min.x + margin || corner.y < hall.min.y + margin ||
      footprint.max.x > hall.max.x - margin || footprint.max.y > hall.max.y - margin) {
    return std::nullopt;
  }
  Boxes taken = doorClearances(s);
  append(taken, raisedIn(s));
  if (hitsAny(inflated(footprint, 2), taken)) return std::nullopt;

  const Pose edge = advanced(facingInto(footprint, heading), run);
  Space with = s;
  with.platforms.push_back({ahead(edge, m.top.y, m.top.x, m.top.z), false});
  for (const int along : m.steps) {
    const Vec top = edge.position + rightOf(heading) * along + Vec{0, 0, m.top.z};
    with.flights.push_back(climbingTo({top, heading}, m.top.z));
    if (!fits(s, with.flights.back(), taken)) return std::nullopt;
  }
  if (!everyExitReachable(with)) return std::nullopt;
  return with;
}

// It leads nowhere. You climb it to look.
Space withLookout(const Space& s, Seed seed) {
  constexpr int leastAbove = 5;
  const auto found = firstOf(30, [&](int i) -> std::optional<Space> {
    const Seed at = seed / i;
    const int width = 2 * between(at / "width", {2, 3});
    const int highest = std::min(7, s.size.z - leastAbove);
    // Later attempts settle for something lower.
    const int level = between(at / "level", {2, std::max(2, highest - i / 6)});
    const auto heading = static_cast<Heading>(between(at / "heading", {0, 3}));
    const int margin = i < 20 ? clearOfWalls : clearOfWalls / 2;
    const Vec corner{between(at / "x", {margin, s.size.x - margin - width}),
                     between(at / "y", {margin, s.size.y - margin - width}), 0};
    const int steps = chance(at / "leftmost", 50) ? 0 : width - stairWidth;
    return withMound(s, {{width, width, level}, {steps}}, corner, heading, margin);
  });
  return found.value_or(s);
}

// A broad dais for an altar, facing the way in, with steps at either end.
Space withDais(const Space& s, Seed seed) {
  constexpr int width = 10, depth = 6;
  const int level = between(seed / "level", {1, 2});
  const Box hall = hallOf(s);
  const Vec corner{(hall.min.x + hall.max.x - width) / 2,
                   hall.max.y - clearOfWalls - depth - level * runPerRise, 0};
  return withMound(s, {{width, depth, level}, {0, width - stairWidth}}, corner,
                   Heading::north, clearOfWalls / 2)
      .value_or(s);
}

// ---- Columns ------------------------------------------------------------------------

// Evenly spaced and centred, well clear of the walls at either end.
std::vector<int> spaced(Range within, int size, int gap) {
  const int room = within.high - within.low - 2 * clearOfWalls - size;
  if (room < 0) return {};
  const int count = room / (size + gap) + 1;
  const int start =
      (within.low + within.high - (count - 1) * (size + gap) - size) / 2;
  std::vector<int> positions;
  for (int i = 0; i < count; ++i) positions.push_back(start + i * (size + gap));
  return positions;
}

constexpr int beamDepth = 2;

Boxes chooseColumns(const Space& s, const Profile& p, Colonnade kind, Seed seed) {
  if (kind == Colonnade::none) return {};
  const int size = 2 * (1 + static_cast<int>(weighted(seed / "size", p.columnSize)));
  const int gap = 2 * between(seed / "gap", p.halfGap);
  const Box hall = hallOf(s);
  const std::vector<int> grid = spaced({hall.min.x, hall.max.x}, size, gap);
  const bool twoRows = kind == Colonnade::twoRows && grid.size() > 2;
  const std::vector<int> xs = twoRows ? std::vector{grid.front(), grid.back()} : grid;

  const Boxes clearances = doorClearances(s), raised = raisedIn(s);
  const int top = s.openAir ? s.size.z - beamDepth : s.size.z;
  Boxes columns;
  for (const int x : xs) {
    for (const int y : spaced({hall.min.y, hall.max.y}, size, gap)) {
      const Box column{{x, y, 0}, {x + size, y + size, top}};
      if (!hitsAny(column, clearances) && !hitsAny(inflated(column, 2), raised)) {
        columns.push_back(column);
      }
    }
  }
  return columns;
}

// Out in the open nothing rests on the columns, so each row carries a beam.
Boxes chooseBeams(const Space& s) {
  if (!s.openAir) return {};
  Boxes beams;
  for (const Box& c : s.columns) {
    const Box over{{c.min.x, c.min.y, c.max.z}, {c.max.x, c.max.y, c.max.z + beamDepth}};
    const auto row = std::ranges::find_if(
        beams, [&](const Box& b) { return b.min.x == c.min.x; });
    if (row == beams.end()) {
      beams.push_back(over);
    } else {
      *row = spanning(row->min, over.max);
    }
  }
  return beams;
}

// ---- Open air -----------------------------------------------------------------------

// Walls with doors stay high enough to hold them. The others may only reach the waist.
std::array<int, 4> chooseWalls(const Space& s, Seed seed) {
  std::array<int, 4> walls{};
  const Boxes doors = doorwaysOf(s);
  for (int h = 0; h < 4; ++h) {
    const auto side = static_cast<Heading>(h);
    const Box wall = onWall(s.size, side, {0, wallOf(s.size, side).length},
                            {0, s.size.z}, -wallThickness);
    int least = floorAt(s, side) + 1;
    for (const Box& door : doors) {
      if (intersects(door, wall)) least = std::max(least, door.max.z + 1);
    }
    const bool low = chance(seed / h / "low", 65);
    walls[static_cast<std::size_t>(h)] =
        low ? std::min(least, s.size.z) : s.size.z;
  }
  return walls;
}

Boxes chooseMonoliths(const Space& s, Seed seed) {
  constexpr int attempts = 26, most = 14, near = 75, far = 190;
  const Box keepClear = inflated(interiorOf(s), 28);
  const Boxes stairs = stairVolumesOf(s);
  Boxes all;
  for (int i = 0; i < attempts && static_cast<int>(all.size()) < most; ++i) {
    const Seed at = seed / i;
    const int reach = i % 2 == 0 ? near : far;
    const Vec size{between(at / "width", {6, 26}), between(at / "depth", {6, 26}), 0};
    const Vec corner{between(at / "x", {-reach, s.size.x + reach - size.x}),
                     between(at / "y", {-reach, s.size.y + reach - size.y}), seaLevel};
    const Box box{corner, corner + size + Vec{0, 0, between(at / "height", {8, 75})}};
    const Box wide = inflated(box, 6);
    if (!intersects(withHeight(box, 0, 1), keepClear) && !hitsAny(wide, stairs) &&
        !hitsAny(wide, all)) {
      all.push_back(box);
    }
  }
  return all;
}

OpenAir chooseOpenAir(const Space& s, Seed seed) {
  const auto walls = chooseWalls(s, seed / "walls");
  // The sun stands low, so it looks over the lowest wall.
  const auto lowest = std::ranges::min_element(walls) - walls.begin();
  return {.dawn = s.journey.happy,
          .rain = !s.journey.happy && chance(seed / "rain", 35),
          .sun = static_cast<Heading>(lowest),
          .walls = walls,
          .monoliths = chooseMonoliths(s, seed / "monoliths")};
}

// ---- The feature --------------------------------------------------------------------

std::optional<Placed> hangPainting(const Space& s, Seed seed) {
  constexpr std::array sides{Heading::north, Heading::east, Heading::west,
                             Heading::south};
  const Boxes doorways = doorwaysOf(s), raised = raisedIn(s);
  const auto order = shuffled(seed / "wall", sides);
  constexpr int perWall = 5;
  return firstOf(perWall * 4, [&](int i) -> std::optional<Placed> {
    const Heading side = order[static_cast<std::size_t>(i / perWall)];
    const int length = wallOf(s.size, side).length;
    const int width = std::clamp(length / 5, 2, 7);
    const int height = std::clamp(s.size.z / 4, 2, 5);
    const int last = length - width - 1;
    const int along =
        i % perWall == 0 ? length / 2 - width / 2 : between(seed / i, {1, last});
    const int low = floorAt(s, side) + 1;
    const Range across{along, along + width}, up{low, low + height};
    const Box view = onWall(s.size, side, across, up, 2);
    const Box behind = onWall(s.size, side, across, up, -wallThickness);
    if (hitsAny(view, s.columns) || hitsAny(view, raised) ||
        hitsAny(inflated(behind, 1), doorways)) {
      return std::nullopt;
    }
    return Placed{Feature::painting, onWall(s.size, side, across, up, 0),
                  turned(side, 2)};
  });
}

// The middle of the last thing you can climb that is not a gallery.
std::optional<Vec> onMound(const Space& s, const Vec& size) {
  if (s.platforms.empty() || s.platforms.back().parapet) return std::nullopt;
  const Box& mass = s.platforms.back().mass;
  if (sizeOf(mass).x < size.x || sizeOf(mass).y < size.y) return std::nullopt;
  return Vec{(mass.min.x + mass.max.x - size.x) / 2,
             (mass.min.y + mass.max.y - size.y) / 2, mass.max.z};
}

int squaredDistance(const Vec& a, const Vec& b) {
  const Vec d = a - b;
  return d.x * d.x + d.y * d.y;
}

// Where something of that size stands exactly between two columns of a row.
std::vector<Vec> betweenColumns(const Space& s, const Vec& size) {
  std::vector<Vec> corners;
  for (const Box& a : s.columns) {
    for (const bool alongRow : {true, false}) {
      const Box* next = nullptr;
      for (const Box& b : s.columns) {
        const bool follows = alongRow ? b.min.y == a.min.y && b.min.x > a.min.x
                                      : b.min.x == a.min.x && b.min.y > a.min.y;
        if (follows && (!next || squaredDistance(a.min, b.min) <
                                     squaredDistance(a.min, next->min))) {
          next = &b;
        }
      }
      if (next) {
        corners.push_back({(a.min.x + next->max.x - size.x) / 2,
                           (a.min.y + next->max.y - size.y) / 2, 0});
      }
    }
  }
  return corners;
}

Vec nearestTo(const Vec& wanted, const std::vector<Vec>& corners) {
  return *std::ranges::min_element(corners, {}, [&](const Vec& corner) {
    return squaredDistance(corner, wanted);
  });
}

std::optional<Placed> standOnFloor(const Space& s, Feature kind, Seed seed) {
  const bool bench =
      kind == Feature::chair && !s.openAir && chance(seed / "bench", 40);
  const auto facing = kind == Feature::altar
                          ? Heading::south
                          : static_cast<Heading>(between(seed / "facing", {0, 3}));
  // Even for a bench, like the columns and the gaps, so that it can stand in the middle.
  const Vec size = kind == Feature::altar ? Vec{4, 2, 1}
                   : bench                ? Vec{2, 2, 1}
                                          : Vec{1, 1, 1};
  const Box hall = hallOf(s);
  const Vec centre{(hall.min.x + hall.max.x - size.x) / 2,
                   (hall.min.y + hall.max.y - size.y) / 2, 0};
  const Vec farEnd{centre.x, hall.max.y - size.y - 2 * clearOfWalls, 0};
  const auto raisedUp = onMound(s, size);
  const auto gaps = bench ? betweenColumns(s, size) : std::vector<Vec>{};
  Boxes taken = doorClearances(s);
  append(taken, s.columns);
  return firstOf(90, [&](int i) -> std::optional<Placed> {
    if (i == 0 && !raisedUp) return std::nullopt;
    // Prefer to keep well clear of the walls; settle for less rather than for nothing.
    const int margin = i < 40 ? clearOfWalls : i < 65 ? clearOfWalls / 2 : 2;
    const Vec random{
        between(seed / i / "x", {hall.min.x + margin, hall.max.x - size.x - margin}),
        between(seed / i / "y", {hall.min.y + margin, hall.max.y - size.y - margin}), 0};
    const Vec free = i > 1 ? random : kind == Feature::altar ? farEnd : centre;
    const Vec corner = i == 0                       ? *raisedUp
                       : i < 65 && !gaps.empty() ? nearestTo(free, gaps)
                                                    : free;
    const Box box{corner, corner + size};
    if (hitsAny(box, taken) || (i > 0 && hitsAny(box, raisedIn(s)))) return std::nullopt;
    Space with = s;
    with.feature = Placed{kind, box, facing, bench};
    return everyExitReachable(with) ? with.feature : std::nullopt;
  });
}

// As large as wanted, if it fits under the ceiling with some air above it.
Sphere sphereUnder(int ceiling, int diameter, int lift) {
  constexpr int leastAbove = 45;
  const int most = ceiling * centimetresPerModule - lift - leastAbove;
  return {std::max(sphereDiameter.low, std::min(diameter, most)), lift, false};
}

// The modules it takes up. Even across, like the halls, so that it can stand in the middle.
Vec boxFor(const Sphere& sphere) {
  const auto modules = [](int length) {
    return (length + centimetresPerModule - 1) / centimetresPerModule;
  };
  const int across = 2 * ((modules(sphere.diameter) + 1) / 2);
  return {across, across, modules(sphere.lift + sphere.diameter)};
}

Boxes withRoomAround(const Boxes& boxes) {
  Boxes all;
  for (const Box& b : boxes) all.push_back(inflated(b, 1));
  return all;
}

std::optional<Placed> standSphere(const Space& s, Seed seed) {
  const int wanted = between(seed / "diameter", sphereDiameter);
  const Box hall = hallOf(s);
  Boxes taken = doorClearances(s);
  append(taken, withRoomAround(s.columns));
  append(taken, raisedIn(s));
  return firstOf(90, [&](int i) -> std::optional<Placed> {
    // Later attempts settle for a smaller one, closer to the walls.
    const int margin = i < 40 ? clearOfWalls : i < 65 ? clearOfWalls / 2 : 2;
    const Sphere sphere =
        sphereUnder(s.size.z, i < 55 ? wanted : sphereDiameter.low, 0);
    const Vec size = boxFor(sphere);
    const Vec centre{(hall.min.x + hall.max.x - size.x) / 2,
                     (hall.min.y + hall.max.y - size.y) / 2, 0};
    const Vec random{
        between(seed / i / "x", {hall.min.x + margin, hall.max.x - size.x - margin}),
        between(seed / i / "y", {hall.min.y + margin, hall.max.y - size.y - margin}), 0};
    const Vec corner = i == 0 ? centre : random;
    const Box box{corner, corner + size};
    if (hitsAny(box, taken)) return std::nullopt;
    Space with = s;
    with.feature = Placed{Feature::sphere, box, Heading::south, false, sphere};
    return everyExitReachable(with) ? with.feature : std::nullopt;
  });
}

std::optional<Placed> placeFeature(const Space& s, Seed seed) {
  switch (s.journey.feature) {
    case Feature::none:
      return std::nullopt;
    case Feature::painting:
      return hangPainting(s, seed);
    case Feature::sphere:
      return standSphere(s, seed);
    default:
      return standOnFloor(s, s.journey.feature, seed);
  }
}

// ---- Water --------------------------------------------------------------------------

enum class PoolShape { central, westEdge, eastEdge, causeway };

Boxes shapePool(const Space& s, PoolShape shape, Seed seed) {
  const Box hall = hallOf(s);
  const int w = sizeOf(hall).x, d = sizeOf(hall).y;
  const int margin =
      std::max(clearOfWalls, std::min(w, d) / between(seed / "margin", {4, 6}));
  const int strip = std::max(2, w / between(seed / "strip", {3, 5}));
  const auto pool = [&](int x0, int y0, int x1, int y1) {
    return Box{hall.min + Vec{x0, y0, -1}, {hall.min.x + x1, hall.min.y + y1, 0}};
  };
  switch (shape) {
    case PoolShape::central:
      return {pool(margin, margin, w - margin, d - margin)};
    case PoolShape::westEdge:
      return {pool(0, 2, strip, d - 2)};
    case PoolShape::eastEdge:
      return {pool(w - strip, 2, w, d - 2)};
    case PoolShape::causeway: {
      const int path = std::max(2, w / 6 * 2);
      const int side = (w - path) / 2;
      return {pool(0, 3, side, d - 3), pool(w - side, 3, w, d - 3)};
    }
  }
  return {};
}

bool worthwhile(const Box& pool) {
  const Vec size = sizeOf(pool);
  return size.x >= 2 && size.y >= 4;
}

Boxes choosePools(const Space& s, const Profile& p, Seed seed) {
  if (!chance(seed / "present", p.poolChance)) return {};
  constexpr std::array shapes{PoolShape::central, PoolShape::westEdge,
                              PoolShape::eastEdge, PoolShape::causeway};
  const auto order = shuffled(seed / "shape", shapes);
  Boxes blocked = doorClearances(s);
  for (const Box& b : raisedIn(s)) blocked.push_back(inflated(b, 1));
  if (s.feature && s.feature->kind != Feature::painting) {
    blocked.push_back(inflated(s.feature->box, 1));
  }
  const auto found =
      firstOf(static_cast<int>(order.size()), [&](int i) -> std::optional<Boxes> {
        Space with = s;
        with.pools = shapePool(s, order[static_cast<std::size_t>(i)], seed);
        const bool fits = std::ranges::all_of(with.pools, [&](const Box& pool) {
          return worthwhile(pool) && !hitsAny(withHeight(pool, 0, 1), blocked);
        });
        return fits && everyExitReachable(with) ? std::optional{with.pools}
                                                : std::nullopt;
      });
  return found.value_or(Boxes{});
}

// A sphere that hovers over a pool, close to the water, with water on every side of it.
std::optional<Placed> floatSphere(const Space& s, Seed seed) {
  const Sphere sphere = sphereUnder(s.size.z, between(seed / "diameter", sphereDiameter),
                                    between(seed / "lift", {15, 35}));
  const Vec size = boxFor(sphere);
  const Boxes columns = withRoomAround(s.columns);
  return firstOf(24, [&](int i) -> std::optional<Placed> {
    const Box& pool = s.pools[static_cast<std::size_t>(i) % s.pools.size()];
    const Vec spare = sizeOf(pool) - size - Vec{2, 2, 0};
    if (spare.x < 0 || spare.y < 0 || size.z > s.size.z) return std::nullopt;
    const Vec middle{(pool.min.x + pool.max.x - size.x) / 2,
                     (pool.min.y + pool.max.y - size.y) / 2, 0};
    const Vec random{pool.min.x + 1 + between(seed / i / "x", {0, spare.x}),
                     pool.min.y + 1 + between(seed / i / "y", {0, spare.y}), 0};
    const Vec corner = i < static_cast<int>(s.pools.size()) ? middle : random;
    const Box box{corner, corner + size};
    return hitsAny(box, columns)
               ? std::nullopt
               : std::optional{Placed{Feature::sphere, box, Heading::south, false, sphere}};
  });
}

// More than half of the spheres float, wherever there can be a pool that is wide enough.
std::optional<Space> withFloatingSphere(const Space& s, Profile p, Seed seed) {
  if (s.journey.feature != Feature::sphere || !chance(seed / "floats", 60)) {
    return std::nullopt;
  }
  p.poolChance = 100;
  return firstOf(6, [&](int i) -> std::optional<Space> {
    Space with = s;
    with.pools = choosePools(s, p, seed / "pools" / i);
    if (with.pools.empty()) return std::nullopt;
    with.feature = floatSphere(with, seed / "sphere" / i);
    return with.feature ? std::optional{with} : std::nullopt;
  });
}

// A thin sheet down the wall, into a pool that touches it.
std::optional<Box> chooseFallingWater(const Space& s, Seed seed) {
  if (!chance(seed / "present", 45)) return std::nullopt;
  const auto touching = std::ranges::find_if(s.pools, [&](const Box& pool) {
    return pool.min.x == 0 || pool.max.x == s.size.x;
  });
  if (touching == s.pools.end()) return std::nullopt;
  const int length = sizeOf(*touching).y;
  const int width = std::max(2, length / between(seed / "width", {2, 4}));
  const int from =
      touching->min.y + between(seed / "along", {0, std::max(0, length - width)});
  const int x = touching->min.x == 0 ? 0 : s.size.x;
  const int wall = wallHeight(s, x == 0 ? Heading::west : Heading::east);
  if (wall < headroom) return std::nullopt;
  const int top = std::max(2, wall * between(seed / "top", {60, 100}) / 100);
  const Box sheet{{x, from, 0}, {x, from + width, top}};
  const Box behind =
      spanning({x == 0 ? -1 : x, from, 0}, {x == 0 ? 0 : x + 1, from + width, top});
  const bool wallIsFree = !hitsAny(behind, doorwaysOf(s)) &&
                          !(s.feature && s.feature->kind == Feature::painting &&
                            intersects(inflated(s.feature->box, 1), inflated(sheet, 1)));
  return wallIsFree ? std::optional{sheet} : std::nullopt;
}

// ---- Light --------------------------------------------------------------------------

Box edgeGlow(const Space& s, Seed seed) {
  const auto side = static_cast<Heading>(between(seed / "side", {0, 3}));
  return onWall(s.size, side, {0, wallOf(s.size, side).length}, {s.size.z - 1, s.size.z},
                1);
}

Box skylight(const Space& s, Seed seed) {
  const Vec size = s.size;
  const int slot = size.x >= 20 ? 2 : 1;
  if (chance(seed / "washes-wall", 50)) {
    return {{0, size.y - slot, size.z}, {size.x, size.y, size.z + 1}};
  }
  const int x = size.x / 2 - slot;
  return {{x, size.y / 4, size.z}, {x + 2 * slot, size.y - size.y / 4, size.z + 1}};
}

// A tall slit that must look out on open sky, not on the back of a stair.
std::optional<Box> dawnWindow(const Space& s, Seed seed) {
  constexpr int openSky = 10;
  constexpr std::array sides{Heading::north, Heading::east, Heading::west};
  const Boxes stairs = stairVolumesOf(s);
  const auto order = shuffled(seed / "side", sides);
  return firstOf(12, [&](int i) -> std::optional<Box> {
    const Heading side = order[static_cast<std::size_t>(i % 3)];
    const int length = wallOf(s.size, side).length;
    const int width = length >= 24 ? 2 : 1;
    const int along = between(seed / i, {1, length - width - 1});
    const Range across{along, along + width}, up{floorAt(s, side) + 1, s.size.z - 1};
    const Box window = onWall(s.size, side, across, up, -wallThickness);
    const Box view = onWall(s.size, side, across, up, -openSky);
    const bool covered =
        (s.feature && intersects(inflated(window, 1), inflated(s.feature->box, 1))) ||
        (s.fallingWater && intersects(inflated(window, 1), inflated(*s.fallingWater, 1)));
    return covered || hitsAny(inflated(view, 1), stairs) ? std::nullopt
                                                         : std::optional{window};
  });
}

std::optional<Box> hangingFixture(const Space& s, Seed seed) {
  const int z = std::min(s.size.z - 1, 4);
  Boxes raised = raisedIn(s);
  if (s.feature && s.feature->sphere) raised.push_back(s.feature->box);
  return firstOf(40, [&](int i) -> std::optional<Box> {
    const Vec centre{s.size.x / 2, s.size.y / 2, z};
    const Vec random{between(seed / i / "x", {1, s.size.x - 2}),
                     between(seed / i / "y", {1, s.size.y - 2}), z};
    const Vec corner = i == 0 ? centre : random;
    const Box lamp{corner, corner + Vec{1, 1, 1}};
    return hitsAny(lamp, s.columns) || hitsAny(withHeight(lamp, z, s.size.z), raised)
               ? std::nullopt
               : std::optional{lamp};
  });
}

// Any warmer, and concrete looks like wood.
constexpr int lampKelvin = 5000, sunKelvin = 5400;

Light chooseLight(const Space& s, const Profile& p, Seed seed) {
  const int strength = between(seed / "strength", p.strength);
  if (s.openAir) {
    return {LightKind::openSky, withHeight(interiorOf(s), s.size.z, s.size.z + 1),
            s.openAir->dawn ? 5200 : 7200, strength};
  }
  const auto wanted = static_cast<LightKind>(weighted(seed / "kind", p.light));
  const Light edge{LightKind::edgeGlow, edgeGlow(s, seed), 5200, strength};
  switch (wanted) {
    case LightKind::edgeGlow:
      return edge;
    case LightKind::skylight:
      return {wanted, skylight(s, seed), s.journey.happy ? sunKelvin : 6800, strength};
    case LightKind::dawnWindow: {
      const auto window = dawnWindow(s, seed);
      return window ? Light{wanted, *window, s.journey.happy ? sunKelvin : 8200, strength}
                    : edge;
    }
    case LightKind::fixture: {
      const auto lamp = hangingFixture(s, seed);
      return lamp ? Light{wanted, *lamp, lampKelvin, strength} : edge;
    }
    case LightKind::openSky:
      break;
  }
  return edge;
}

// Water can only fall on a floating sphere from solid concrete right above it.
bool chooseDripping(const Space& s, Seed seed) {
  if (!s.feature || !s.feature->sphere || s.feature->sphere->lift == 0 || s.openAir) {
    return false;
  }
  const Box above = withHeight(s.feature->box, s.size.z, s.size.z + 1);
  return !intersects(above, s.light.source) && chance(seed, 65);
}

// A slot in the ceiling along one side of what is dripped on. Light from there grazes the wet
// surface, and leaves the ceiling above it whole for the drops.
std::optional<Box> slotBeside(const Space& s, const Box& on) {
  const Box above = withHeight(on, s.size.z, s.size.z + 1);
  Boxes slots(4, above);
  slots[0].min.y = above.max.y, slots[0].max.y = above.max.y + 1;
  slots[1].min.x = above.max.x, slots[1].max.x = above.max.x + 1;
  slots[2].min.y = above.min.y - 1, slots[2].max.y = above.min.y;
  slots[3].min.x = above.min.x - 1, slots[3].max.x = above.min.x;
  const Box hall = hallOf(s);
  const auto isFree = [&](const Box& slot) {
    const Box under = withHeight(slot, s.size.z - 1, s.size.z);
    const Box around = inflated(slot, 1);
    return around.min.x >= hall.min.x && around.max.x <= hall.max.x &&
           around.min.y >= hall.min.y && around.max.y <= hall.max.y && !hitsAny(under, s.columns) &&
           !intersects(around, s.light.source);
  };
  const auto slot = std::ranges::find_if(slots, isFree);
  return slot == slots.end() ? std::nullopt : std::optional{*slot};
}

std::optional<Light> chooseAccent(const Space& s) {
  if (!s.feature || s.openAir) return std::nullopt;
  const Box& on = s.feature->box;
  const int strength = std::max(8, s.light.strength / 2);
  if (s.feature->kind == Feature::altar) {
    return Light{LightKind::skylight, withHeight(on, s.size.z, s.size.z + 1), 6800,
                 strength};
  }
  if (s.feature->kind == Feature::chair) {
    const int z = std::min(on.max.z + 1, s.size.z - 1);
    return Light{LightKind::fixture, withHeight(on, z, z + 1), lampKelvin, strength};
  }
  if (s.feature->kind == Feature::sphere) {
    const Box above = withHeight(on, s.size.z, s.size.z + 1);
    const auto source = s.feature->sphere->dripping ? slotBeside(s, on)
                        : intersects(above, s.light.source) ? std::nullopt
                                                            : std::optional{above};
    if (!source) return std::nullopt;
    return Light{LightKind::skylight, *source, 6800, strength};
  }
  const Vec centre{(on.min.x + on.max.x) / 2, (on.min.y + on.max.y) / 2, 0};
  const Vec inside{std::clamp(centre.x, 0, s.size.x - 1),
                   std::clamp(centre.y, 0, s.size.y - 1),
                   std::min(on.max.z + 1, s.size.z - 1)};
  return Light{LightKind::fixture, {inside, inside + Vec{1, 1, 1}}, lampKelvin, strength};
}

// ---- Sound --------------------------------------------------------------------------

Sound chooseSound(const Space& s, const Profile& p, Seed seed) {
  return {.humHertz = between(seed / "hertz", p.humHertz),
          .humLevel = between(seed / "level", p.humLevel),
          .thumpEverySeconds = between(seed / "thump", p.thumpSeconds),
          .waterLevel = s.fallingWater    ? 35
                        : s.pools.empty() ? 0
                                          : 8};
}

// ---- Concrete -----------------------------------------------------------------------

Casting chooseCasting(const Space& s, Seed seed) {
  constexpr std::array weights{50, 30, 20};
  const int damp = between(seed / "damp", {10, 45}) + (s.pools.empty() ? 0 : 15) +
                   (s.fallingWater ? 15 : 0) + (s.openAir ? 25 : 0);
  return {static_cast<Formwork>(weighted(seed / "formwork", weights)), damp};
}

}  // namespace

// ---- Public -------------------------------------------------------------------------

Box interiorOf(const Space& s) { return {{0, 0, 0}, s.size}; }

Box hallOf(const Space& s) {
  Box hall = interiorOf(s);
  if (!s.gallery) return hall;
  switch (s.gallery->side) {
    case Heading::north:
      hall.max.y -= s.gallery->depth;
      break;
    case Heading::east:
      hall.max.x -= s.gallery->depth;
      break;
    case Heading::south:
      hall.min.y += s.gallery->depth;
      break;
    case Heading::west:
      hall.min.x += s.gallery->depth;
      break;
  }
  return hall;
}

int floorAt(const Space& s, Heading side) {
  return s.gallery && s.gallery->side == side ? s.gallery->level : 0;
}

int wallHeight(const Space& s, Heading side) {
  return s.openAir ? s.openAir->walls[static_cast<std::size_t>(side)] : s.size.z;
}

Box solidOf(const Flight& f) {
  return withHeight(f.leg.volume, f.leg.start.position.z,
                    f.leg.start.position.z + f.leg.rise);
}

std::vector<Box> stairVolumesOf(const Space& s) {
  Boxes all;
  if (s.arrival) append(all, volumesOf(*s.arrival));
  for (const Exit& e : s.exits) append(all, volumesOf(e.stair));
  return all;
}

std::vector<Box> doorwaysOf(const Space& s) {
  Boxes all;
  if (s.arrival) {
    all.push_back(ahead(advanced(s.entry, -wallThickness), wallThickness,
                        s.arrival->width, s.arrival->headroom));
  }
  for (const Exit& e : s.exits) {
    all.push_back(ahead(advanced(e.stair.start, -wallThickness), wallThickness,
                        e.stair.width, e.stair.headroom));
  }
  return all;
}

Node beginDream(Seed seed) {
  return {seed / "space", beginJourney(seed / "journey"), std::nullopt};
}

Node follow(const Space& s, std::size_t exit) {
  const Exit& taken = s.exits[exit];
  return {taken.seed, taken.journey, taken.stair};
}

// Each step sees everything decided before it.
Space generate(const Node& node) {
  const Seed seed = node.seed;
  const Profile& usual = profileOf(node.journey.mood);
  const Profile sized =
      chance(seed / "large", usual.largeChance) ? enlarged(usual) : usual;
  const Profile profile = node.journey.happy ? brightened(sized) : sized;

  Space s;
  s.seed = seed;
  s.journey = node.journey;
  const Vec bare = chooseSize(profile, seed / "size");
  const Feature feature = node.journey.feature;
  const Intent intent = intentOf(profile, bare, feature, seed / "intent");
  s.size = madeRoomFor(intent, feature, bare);
  s.gallery = intent.gallery;

  const Range range = doorRange(s, Heading::south, stairWidth);
  const int along = chance(seed / "entry-centred", 60) ? middleOf(range)
                                                       : between(seed / "entry", range);
  s.entry = {{along, 0, floorAt(s, Heading::south)}, Heading::north};
  if (node.arrival) {
    s.arrival = apply(mapping(node.arrival->end, advanced(s.entry, -wallThickness)),
                      *node.arrival);
  }

  if (intent.openAir) s.openAir.emplace();
  s.exits = chooseExits(s, seed / "exits");
  if (intent.openAir) s.openAir = chooseOpenAir(s, seed / "open-air");
  s = withGallery(s, seed / "gallery");
  if (intent.lookout) s = withLookout(s, seed / "lookout");
  if (feature == Feature::altar) s = withDais(s, seed / "dais");
  s.columns = chooseColumns(s, profile, intent.colonnade, seed / "columns");
  s.beams = chooseBeams(s);
  if (const auto afloat = withFloatingSphere(s, profile, seed / "afloat")) {
    s = *afloat;
  } else {
    s.feature = placeFeature(s, seed / "feature");
    s.pools = choosePools(s, profile, seed / "pools");
  }
  s.fallingWater = chooseFallingWater(s, seed / "falling-water");
  s.light = chooseLight(s, profile, seed / "light");
  if (chooseDripping(s, seed / "dripping")) s.feature->sphere->dripping = true;
  s.accent = chooseAccent(s);
  s.sound = chooseSound(s, profile, seed / "sound");
  s.casting = chooseCasting(s, seed / "casting");
  return s;
}

}  // namespace concrete
