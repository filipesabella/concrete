#pragma once
// A space as plain solid blocks, for an engine to raise. Boxes and poses here are in
// whole centimetres; everything else in the generator is in modules.
//
// Rooms and stairs each carry half a module of concrete around their air. They are never
// closer than one module, so no two shells overlap and no surface is drawn twice.

#include <vector>

#include "space.hpp"

namespace concrete {

// Furniture is cast in one piece, so it has no joints, tie holes or stains.
enum class Finish { concrete, furniture, water, fallingWater, object, canvas };

// Edges that were cast with a chamfer, as every real one is. Blocks that only make up a
// larger wall have none, so that their seams do not show.
enum class Chamfer { none, top, all };

struct Block {
  Box box;
  Finish finish = Finish::concrete;
  Chamfer chamfer = Chamfer::none;
};

// A flat luminous panel, or a lamp that shines all around when `towards` is zero.
struct Glow {
  Box box;
  Vec towards;
  int kelvin = 4000;
  int strength = 0;  // 0-100, as in Light
};

// Drops that fall from a hole in the ceiling onto a ball, and off it into the water: the
// heights of where they hang, and of the water.
struct Dripping {
  int from = 0, water = 0;
};

struct Ball {
  Vec centre;
  int radius = 0;
  std::optional<Dripping> dripping;
};

// Where it falls: into the room, and past those of its walls that one can look over.
struct Rain {
  Box room, shelter;           // it stays dry under the shelter, if that has a size
  std::array<int, 4> walls{};  // the height of their tops, by heading
};

struct Sky {
  bool dawn = false;
  Vec sun;  // the way to it, along the ground
  int strength = 0;  // 0-100, as in Light
  std::optional<Rain> rain;
};

struct Blocks {
  std::vector<Block> solid;
  std::vector<Box> barriers;  // unseen, but nobody walks through them
  std::vector<Glow> glows;
  std::optional<Ball> ball;
  std::optional<Sky> sky;
  Casting casting;
  std::optional<int> floor;  // the height of a room's floor; damp rises from it
};

Box inCentimetres(const Box&);
Transform inCentimetres(const Transform&);

Blocks blocksOf(const Space&);  // without its stairs
Blocks blocksOf(const Stair&);
Blocks apply(const Transform&, const Blocks&);
Rain apply(const Transform&, const Rain&);

// The air a thing encloses, and the holes where it opens onto something else.
struct Cavity {
  std::vector<Box> air, openings;
  std::vector<Box> sky;  // above it all, for a space in the open
};

Cavity cavityOf(const Space&);
Cavity cavityOf(const Stair&);

// What is left of the boxes once the holes are cut out of them.
std::vector<Box> without(const std::vector<Box>& boxes, const std::vector<Box>& holes);

}  // namespace concrete
