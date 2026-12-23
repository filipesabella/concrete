#include "blocks.hpp"

#include <algorithm>
#include <cstdlib>

namespace concrete {
namespace {

using Boxes = std::vector<Box>;

constexpr int module = centimetresPerModule;
constexpr int shell = module / 2;
constexpr int waterBelowFloor = 12;
constexpr int skyHeight = 50 * module;

constexpr Pose inCentimetres(const Pose& p) { return {p.position * module, p.heading}; }

void append(Boxes& to, const Boxes& from) {
  to.insert(to.end(), from.begin(), from.end());
}

// The parts of `b` outside `hole`: below, above, then the four sides between.
Boxes cut(const Box& b, const Box& hole) {
  if (!intersects(b, hole)) return {b};
  const Vec low{std::max(b.min.x, hole.min.x), std::max(b.min.y, hole.min.y),
                std::max(b.min.z, hole.min.z)};
  const Vec high{std::min(b.max.x, hole.max.x), std::min(b.max.y, hole.max.y),
                 std::min(b.max.z, hole.max.z)};
  const Boxes parts{
      {b.min, {b.max.x, b.max.y, low.z}},
      {{b.min.x, b.min.y, high.z}, b.max},
      {{b.min.x, b.min.y, low.z}, {low.x, b.max.y, high.z}},
      {{high.x, b.min.y, low.z}, {b.max.x, b.max.y, high.z}},
      {{low.x, b.min.y, low.z}, {high.x, low.y, high.z}},
      {{low.x, high.y, low.z}, {high.x, b.max.y, high.z}},
  };
  Boxes kept;
  std::ranges::copy_if(parts, std::back_inserter(kept), [](const Box& p) {
    const Vec s = sizeOf(p);
    return s.x > 0 && s.y > 0 && s.z > 0;
  });
  return kept;
}

// Concrete around the air, as blocks that never overlap.
Boxes shellAround(const Cavity& c) {
  Boxes holes = c.air;
  append(holes, c.openings);
  append(holes, c.sky);
  Boxes all;
  for (const Box& air : c.air) {
    append(all, without({inflated(air, shell)}, holes));
    holes.push_back(inflated(air, shell));
  }
  return all;
}

std::vector<Block> finished(const Boxes& boxes, Finish finish,
                            Chamfer chamfer = Chamfer::none) {
  std::vector<Block> all;
  for (const Box& b : boxes) all.push_back({b, finish, chamfer});
  return all;
}

// ---- Stairs -------------------------------------------------------------------------

Boxes stepsOf(const Leg& leg, int width) {
  constexpr int risersPerModule = 6;
  constexpr int riser = module / risersPerModule;
  constexpr int tread = runPerRise * riser;
  const int steps = std::abs(leg.rise) * risersPerModule;
  const int bottom = std::min(0, leg.rise) * module;
  const Pose start = inCentimetres(leg.start);
  Boxes all;
  const auto fill = [&](int from, int length, int height) {
    if (length == 0 || height == bottom) return;
    const Pose foot = advanced(start, from);
    all.push_back(ahead({foot.position + Vec{0, 0, bottom}, foot.heading}, length,
                        width * module, height - bottom));
  };
  const int foot = leg.flatBefore * module;
  fill(0, foot, 0);
  for (int i = 0; i < steps; ++i) {
    fill(foot + i * tread, tread, (leg.rise > 0 ? riser : -riser) * (i + 1));
  }
  fill(foot + steps * tread, leg.flatAfter * module, leg.rise * module);
  return all;
}

// ---- Levels -------------------------------------------------------------------------

bool holds(const Box& b, int x, int y) {
  return x >= b.min.x && x < b.max.x && y >= b.min.y && y < b.max.y;
}

// Whether one of the edge squares of a platform needs a parapet: not against a wall, nor
// where another floor or a flight of steps carries on.
bool isEdge(const Space& s, const Box& mass, Heading side, const Vec& square) {
  const Vec out = square + forward(side);
  if (!holds(interiorOf(s), out.x, out.y)) return false;
  const bool floorGoesOn = std::ranges::any_of(s.platforms, [&](const Platform& p) {
    return p.mass.max.z == mass.max.z && holds(p.mass, out.x, out.y);
  });
  const bool stepsArrive = std::ranges::any_of(s.flights, [&](const Flight& f) {
    return f.leg.start.position.z + f.leg.rise == mass.max.z &&
           f.leg.start.heading == turned(side, 2) &&
           holds(f.leg.volume, out.x, out.y);
  });
  return !floorGoesOn && !stepsArrive;
}

// The square of a platform at the left end of one of its edges, seen from inside.
Vec cornerOf(const Box& mass, Heading side) {
  const Vec last = mass.max - Vec{1, 1, 1};
  switch (side) {
    case Heading::north:
      return {mass.min.x, last.y, 0};
    case Heading::east:
      return {last.x, last.y, 0};
    case Heading::south:
      return {last.x, mass.min.y, 0};
    case Heading::west:
      return {mass.min.x, mass.min.y, 0};
  }
  return {};
}

// Slabs hung on the outside of the edge, so that they take no floor away.
Boxes parapetsOn(const Space& s, const Box& mass) {
  constexpr int thickness = 15, height = module;
  const int foot = std::max(mass.min.z, mass.max.z - 1) * module;
  const int top = mass.max.z * module + height;
  Boxes all;
  for (int h = 0; h < 4; ++h) {
    const auto side = static_cast<Heading>(h), next = turned(side, 1);
    const Vec corner = cornerOf(mass, side), along = rightOf(side);
    const int length = std::abs(along.x) * sizeOf(mass).x +
                       std::abs(along.y) * sizeOf(mass).y;
    const auto needed = [&](int i) {
      return i < length && isEdge(s, mass, side, corner + along * i);
    };
    // The floor corner where this edge begins.
    const Pose left{corner + Vec{side == Heading::east || side == Heading::south ? 1 : 0,
                                 side == Heading::north || side == Heading::east ? 1 : 0,
                                 0},
                    side};
    for (int from = 0; from < length; ++from) {
      if (!needed(from)) continue;
      int to = from;
      while (needed(to)) ++to;
      // Around a corner, one of the two slabs has to cover it.
      const bool turns = to == length && isEdge(s, mass, next, corner + along * (to - 1));
      const Pose start{left.position * module + along * (from * module) + Vec{0, 0, foot},
                       side};
      all.push_back(ahead(start, thickness,
                          (to - from) * module + (turns ? thickness : 0), top - foot));
      from = to;
    }
  }
  return all;
}

// Everything one can climb. Each part is cut around those before it.
std::vector<Block> levelsOf(const Space& s) {
  Boxes taken;
  std::vector<Block> all;
  const auto add = [&](const Boxes& boxes, Chamfer chamfer) {
    for (const Box& b : boxes) {
      const Boxes left = without({b}, taken);
      for (const Block& part : finished(left, Finish::concrete, chamfer)) {
        all.push_back(part);
      }
      taken.push_back(b);
    }
  };
  for (const Platform& p : s.platforms) add({inCentimetres(p.mass)}, Chamfer::top);
  for (const Flight& f : s.flights) add(stepsOf(f.leg, f.width), Chamfer::top);
  for (const Platform& p : s.platforms) {
    if (p.parapet) add(parapetsOn(s, p.mass), Chamfer::all);
  }
  return all;
}

// ---- Open air -----------------------------------------------------------------------

Box withHeight(const Box& b, int low, int high) {
  return {{b.min.x, b.min.y, low}, {b.max.x, b.max.y, high}};
}

Rain rainOn(const Space& s) {
  Rain rain{inCentimetres(interiorOf(s)), {}, {}};
  const auto hanging = std::ranges::find_if(
      s.platforms, [](const Platform& p) { return p.mass.min.z > 0; });
  if (hanging != s.platforms.end()) rain.shelter = inCentimetres(hanging->mass);
  for (int h = 0; h < 4; ++h) {
    rain.walls[static_cast<std::size_t>(h)] =
        wallHeight(s, static_cast<Heading>(h)) * module;
  }
  return rain;
}

// Everything above the walls. A corner is as high as the higher of its two walls.
Boxes skyOver(const Space& s) {
  const auto height = [&](Heading side) { return wallHeight(s, side) * module; };
  const int north = height(Heading::north), east = height(Heading::east),
            south = height(Heading::south), west = height(Heading::west);
  const int w = s.size.x * module, d = s.size.y * module;
  const auto over = [](int x0, int y0, int x1, int y1, int low) {
    return Box{{x0, y0, low}, {x1, y1, skyHeight}};
  };
  return {
      over(0, 0, w, d, s.size.z * module),
      over(0, d, w, d + shell, north),
      over(w, 0, w + shell, d, east),
      over(0, -shell, w, 0, south),
      over(-shell, 0, 0, d, west),
      over(w, d, w + shell, d + shell, std::max(north, east)),
      over(w, -shell, w + shell, 0, std::max(south, east)),
      over(-shell, -shell, 0, 0, std::max(south, west)),
      over(-shell, d, 0, d + shell, std::max(north, west)),
  };
}

Boxes shellsOf(const Boxes& airs) {
  Boxes all;
  for (const Box& air : airs) all.push_back(inflated(inCentimetres(air), shell));
  return all;
}

// The sea, and everything that reaches down into it: what is far away, and what carries
// this space and its stairs.
void addSurroundings(const Space& s, Blocks& out) {
  constexpr int bed = (seaLevel - 3) * module, reach = 1500 * module;
  const Boxes stairs = shellsOf(stairVolumesOf(s));
  Boxes housings = stairs;
  append(housings, shellsOf(s.pools));
  const Box room = inflated(inCentimetres(interiorOf(s)), shell);

  Boxes carried{withHeight(room, bed, room.min.z)};
  for (const Box& stair : stairs) {
    if (stair.min.z > bed) carried.push_back(withHeight(stair, bed, stair.min.z));
  }
  housings.push_back(withHeight(room, room.min.z, s.size.z * module));
  Boxes standing;
  for (const Box& mass : carried) {
    append(standing, without({mass}, housings));
    housings.push_back(mass);
  }
  for (const Box& monolith : s.openAir->monoliths) {
    standing.push_back(withHeight(inCentimetres(monolith), bed,
                                  inCentimetres(monolith).max.z));
  }
  for (const Block& b : finished(standing, Finish::concrete)) out.solid.push_back(b);

  const Box sea = withHeight(inflated(room, reach), bed, seaLevel * module);
  for (const Block& b : finished(without({sea}, stairs), Finish::water)) {
    out.solid.push_back(b);
  }
}

// From high up on the steps one could otherwise walk out over a low wall.
Boxes barriersOnWalls(const Space& s) {
  constexpr int above = 4 * module;
  Boxes all;
  for (const Box& sky : skyOver(s)) {
    const bool overWall = sky.min.x < 0 || sky.min.y < 0 ||
                          sky.max.x > s.size.x * module || sky.max.y > s.size.y * module;
    if (overWall) all.push_back(withHeight(sky, sky.min.z, s.size.z * module + above));
  }
  return all;
}

// Just enough to see by. Only the way to a happy space glows yellow.
Glow landingGlow(const Box& landing, bool warm) {
  constexpr int half = 15, thickness = 2;
  const Box air = inCentimetres(landing);
  const Vec middle{(air.min.x + air.max.x) / 2, (air.min.y + air.max.y) / 2, air.max.z};
  return {{middle - Vec{half, half, thickness}, middle + Vec{half, half, 0}},
          {0, 0, -1},
          warm ? 3000 : 6800,
          warm ? 6 : 3};
}

// ---- What stands in a space ---------------------------------------------------------

// A slab on two short walls.
Boxes benchAt(const Vec& centre, const Vec& ahead, const Vec& side) {
  constexpr int half = 16, reach = 66, seat = 45, slab = 13;
  constexpr int leg = 14, inset = 14, setBack = 4;
  const Vec top{0, 0, seat}, under{0, 0, seat - slab};
  const auto wall = [&](int from) {
    return spanning(centre + side * from - ahead * (half - setBack),
                    centre + side * (from + leg) + ahead * (half - setBack) + under);
  };
  return {spanning(centre - side * reach - ahead * half + under,
                   centre + side * reach + ahead * half + top),
          wall(-reach + inset), wall(reach - inset - leg)};
}

Boxes blocksOf(const Placed& placed) {
  const Box b = inCentimetres(placed.box);
  switch (placed.kind) {
    case Feature::painting: {
      constexpr int thickness = 6;
      const Vec out = forward(placed.facing) * thickness;
      return {spanning(b.min, b.max + out)};
    }
    case Feature::chair: {
      constexpr int half = 23, seat = 45, back = 6;
      const Vec centre{(b.min.x + b.max.x) / 2, (b.min.y + b.max.y) / 2, b.min.z};
      const Vec ahead = forward(placed.facing), side = rightOf(placed.facing);
      if (placed.bench) return benchAt(centre, ahead, side);
      const Vec rear = centre - ahead * half - side * half;
      return {spanning(rear, rear + (ahead + side) * (2 * half) + Vec{0, 0, seat}),
              spanning(rear + Vec{0, 0, seat},
                       rear + ahead * back + side * (2 * half) + Vec{0, 0, module})};
    }
    default:
      return {b};
  }
}

Box waterIn(const Box& pool) {
  const Box b = inCentimetres(pool);
  return {b.min, {b.max.x, b.max.y, b.max.z - waterBelowFloor}};
}

// The slot in the wall that the water runs out of. It ends inside the wall, so it is dark,
// and some way below the top, so that a low wall in the open is not notched. The higher up,
// the taller, or nobody would see it from the floor.
Box slitFor(const Box& fallingWater) {
  constexpr int depth = 32, below = 30;
  const Box b = inCentimetres(fallingWater);
  const int height = std::clamp(b.max.z / 150, 5, 13);
  const Vec back{b.min.x == 0 ? -depth : depth, 0, 0};
  const int top = b.max.z - below;
  return spanning({b.min.x, b.min.y, top - height}, Vec{b.min.x, b.max.y, top} + back);
}

// The sheet gets some thickness, on whichever side of it the room is, and just covers the
// lower lip of its slit.
Box fallingWaterIn(const Box& fallingWater) {
  constexpr int thickness = 4, overLip = 2;
  const Box b = inCentimetres(fallingWater);
  const Vec into{b.min.x == 0 ? thickness : -thickness, 0, 0};
  const int top = slitFor(fallingWater).min.z + overLip;
  return spanning(b.min - Vec{0, 0, waterBelowFloor}, Vec{b.max.x, b.max.y, top} + into);
}

constexpr int dripHoleDepth = 32;

Ball ballOf(const Space& s) {
  const Box b = inCentimetres(s.feature->box);
  const Sphere& sphere = *s.feature->sphere;
  const int radius = sphere.diameter / 2;
  return {{(b.min.x + b.max.x) / 2, (b.min.y + b.max.y) / 2, b.min.z + sphere.lift + radius},
          radius,
          sphere.dripping
              ? std::optional{Dripping{s.size.z * module + dripHoleDepth, b.min.z - waterBelowFloor}}
              : std::nullopt};
}

// The hole in the ceiling that the drops come from. Like the slits, it ends in the dark.
Box holeOver(const Ball& ball) {
  constexpr int half = 4;
  const Vec top{ball.centre.x, ball.centre.y, ball.dripping->from};
  return {top - Vec{half, half, dripHoleDepth}, top + Vec{half, half, 0}};
}

// ---- Light --------------------------------------------------------------------------

bool isRecess(const Light& light) {
  return light.kind == LightKind::skylight || light.kind == LightKind::dawnWindow;
}

// The way from a window, outside the walls, into the room.
Vec inwards(const Box& window, const Vec& size) {
  if (window.max.x <= 0) return {1, 0, 0};
  if (window.min.x >= size.x) return {-1, 0, 0};
  return window.max.y <= 0 ? Vec{0, 1, 0} : Vec{0, -1, 0};
}

// The face of the box that looks `towards`, pushed to the far side of the box.
Box farFace(const Box& b, const Vec& towards) {
  constexpr int thickness = 2;
  const auto low = [](int way, int from, int to) {
    return way < 0 ? to - thickness : from;
  };
  const auto high = [](int way, int from, int to) {
    return way > 0 ? from + thickness : to;
  };
  return {{low(towards.x, b.min.x, b.max.x), low(towards.y, b.min.y, b.max.y),
           low(towards.z, b.min.z, b.max.z)},
          {high(towards.x, b.min.x, b.max.x), high(towards.y, b.min.y, b.max.y),
           high(towards.z, b.min.z, b.max.z)}};
}

Glow glowOf(const Light& light, const Vec& size) {
  const Box source = inCentimetres(light.source);
  if (light.kind == LightKind::fixture) {
    constexpr int half = 18;  // the same lamp, whatever it hangs over
    const Vec middle{(source.min.x + source.max.x) / 2, (source.min.y + source.max.y) / 2,
                     (source.min.z + source.max.z) / 2};
    const Vec reach{half, half, half};
    return {{middle - reach, middle + reach}, {}, light.kelvin, light.strength};
  }
  const Vec towards =
      light.kind == LightKind::dawnWindow ? inwards(light.source, size) : Vec{0, 0, -1};
  return {farFace(source, towards), towards, light.kelvin, light.strength};
}

// What the lamp hangs from.
Box cordOf(const Glow& lamp, int ceiling) {
  constexpr int half = 1;
  const Vec middle{(lamp.box.min.x + lamp.box.max.x) / 2,
                   (lamp.box.min.y + lamp.box.max.y) / 2, 0};
  return {middle + Vec{-half, -half, lamp.box.max.z}, middle + Vec{half, half, ceiling}};
}

std::vector<Light> lightsOf(const Space& s) {
  return s.accent ? std::vector{s.light, *s.accent} : std::vector{s.light};
}

}  // namespace

// ---- Public -------------------------------------------------------------------------

Box inCentimetres(const Box& b) { return {b.min * module, b.max * module}; }

Transform inCentimetres(const Transform& t) {
  return {t.quarterTurns, t.offset * module};
}

Boxes without(const Boxes& boxes, const Boxes& holes) {
  Boxes left = boxes;
  for (const Box& hole : holes) {
    Boxes next;
    for (const Box& b : left) append(next, cut(b, hole));
    left = std::move(next);
  }
  return left;
}

Cavity cavityOf(const Space& s) {
  Cavity c{{inCentimetres(interiorOf(s))}, {}, {}};
  for (const Box& pool : s.pools) c.air.push_back(inCentimetres(pool));
  for (const Light& light : lightsOf(s)) {
    if (isRecess(light)) c.air.push_back(inCentimetres(light.source));
  }
  for (const Box& door : doorwaysOf(s)) c.openings.push_back(inCentimetres(door));
  if (s.fallingWater) c.openings.push_back(slitFor(*s.fallingWater));
  if (s.feature && s.feature->sphere && s.feature->sphere->dripping) {
    c.openings.push_back(holeOver(ballOf(s)));
  }
  if (s.openAir) c.sky = skyOver(s);
  return c;
}

// The stair reaches through its half of the wall at either door.
Cavity cavityOf(const Stair& s) {
  Cavity c;
  for (const Box& v : volumesOf(s)) c.air.push_back(inCentimetres(v));
  const auto passage = [&](const Pose& door, int depth) {
    return ahead(inCentimetres(door), depth, s.width * module, s.headroom * module);
  };
  c.openings = {passage(s.start, -shell), passage(s.end, shell)};
  return c;
}

Blocks blocksOf(const Stair& s) {
  Boxes all = shellAround(cavityOf(s));
  for (const Leg& leg : s.legs) append(all, stepsOf(leg, s.width));
  return {finished(all, Finish::concrete),
          {},
          {landingGlow(s.landings[0], s.warm), landingGlow(s.landings[1], s.warm)},
          {},
          {},
          {},
          {}};
}

Blocks blocksOf(const Space& s) {
  Blocks out{finished(shellAround(cavityOf(s)), Finish::concrete), {}, {}, {}, {}, s.casting, 0};
  const auto add = [&](const Boxes& boxes, Finish finish,
                       Chamfer chamfer = Chamfer::none) {
    for (const Block& b : finished(boxes, finish, chamfer)) out.solid.push_back(b);
  };
  for (const Block& b : levelsOf(s)) out.solid.push_back(b);
  for (const Box& c : s.columns) {
    add({inCentimetres(c)}, Finish::concrete, Chamfer::all);
  }
  for (const Box& b : s.beams) add({inCentimetres(b)}, Finish::concrete, Chamfer::all);
  for (const Box& pool : s.pools) {
    add({waterIn(pool)}, Finish::water);
    // All the way up, so that nobody lands in the water either.
    const Box b = inCentimetres(pool);
    out.barriers.push_back(withHeight(b, b.min.z, s.size.z * module));
  }
  if (s.fallingWater) add({fallingWaterIn(*s.fallingWater)}, Finish::fallingWater);
  if (s.feature && s.feature->sphere) {
    out.ball = ballOf(s);
  } else if (s.feature) {
    const bool cast = s.feature->kind == Feature::chair;
    add(blocksOf(*s.feature),
        cast                                   ? Finish::furniture
        : s.feature->kind == Feature::painting ? Finish::canvas
                                               : Finish::object,
        cast ? Chamfer::all : Chamfer::none);
  }
  if (s.openAir) {
    out.sky = Sky{s.openAir->dawn, forward(s.openAir->sun), s.light.strength,
                  s.openAir->rain ? std::optional{rainOn(s)} : std::nullopt};
    addSurroundings(s, out);
    append(out.barriers, barriersOnWalls(s));
    return out;
  }
  for (const Light& light : lightsOf(s)) {
    const Glow glow = glowOf(light, s.size);
    out.glows.push_back(glow);
    if (light.kind == LightKind::fixture) {
      add({cordOf(glow, s.size.z * module)}, Finish::object);
    }
  }
  return out;
}

Rain apply(const Transform& t, const Rain& rain) {
  Rain out{apply(t, rain.room), apply(t, rain.shelter), {}};
  for (int h = 0; h < 4; ++h) {
    const Heading now = turned(static_cast<Heading>(h), t.quarterTurns);
    out.walls[static_cast<std::size_t>(now)] =
        rain.walls[static_cast<std::size_t>(h)] + t.offset.z;
  }
  return out;
}

Blocks apply(const Transform& t, const Blocks& blocks) {
  Blocks out = blocks;
  for (Block& b : out.solid) b.box = apply(t, b.box);
  for (Box& b : out.barriers) b = apply(t, b);
  for (Glow& g : out.glows) {
    g.box = apply(t, g.box);
    g.towards = rotated(g.towards, t.quarterTurns);
  }
  if (out.ball) {
    out.ball->centre = apply(t, out.ball->centre);
    if (auto& dripping = out.ball->dripping) {
      dripping = Dripping{dripping->from + t.offset.z, dripping->water + t.offset.z};
    }
  }
  if (out.floor) out.floor = apply(t, Box{{0, 0, *out.floor}, {0, 0, *out.floor}}).min.z;
  if (out.sky) out.sky->sun = rotated(out.sky->sun, t.quarterTurns);
  if (out.sky && out.sky->rain) out.sky->rain = apply(t, *blocks.sky->rain);
  return out;
}

}  // namespace concrete
