#pragma once
// The second layer: one space, its proportions and what stands in it. Generation is a
// pure function of a Node, so a discarded space comes back identical.

#include <array>
#include <optional>
#include <vector>

#include "grid.hpp"
#include "journey.hpp"
#include "random.hpp"
#include "stair.hpp"

namespace concrete {

// All you need to keep in order to return to a space.
struct Node {
  Seed seed;
  Journey journey;
  std::optional<Stair> arrival;  // empty only for the first space
};

struct Exit {
  Stair stair;
  Seed seed;
  Journey journey;  // what waits at the other end
  friend bool operator==(const Exit&, const Exit&) = default;
};

enum class LightKind { edgeGlow, skylight, dawnWindow, fixture, openSky };

struct Light {
  LightKind kind = LightKind::edgeGlow;
  Box source;
  int kelvin = 4000;
  int strength = 0;  // 0-100, relative to the brightest light in the dream
  friend constexpr bool operator==(const Light&, const Light&) = default;
};

// Cast in one piece. In whole centimetres, because it need not keep to the module.
struct Sphere {
  int diameter = 150;
  int lift = 0;           // from the floor to its lowest point; only ever over water
  bool dripping = false;  // water falls on it from the ceiling, and from it into the pool
  friend constexpr bool operator==(const Sphere&, const Sphere&) = default;
};

struct Placed {
  Feature kind = Feature::none;
  Box box;  // a painting has no thickness
  Heading facing = Heading::south;
  bool bench = false;  // a chair without a back, for more than one
  std::optional<Sphere> sphere = std::nullopt;  // stands or floats in the middle of the box
  friend constexpr bool operator==(const Placed&, const Placed&) = default;
};

struct Sound {
  int humHertz = 0;
  int humLevel = 0;           // 0-100
  int thumpEverySeconds = 0;  // 0 is never
  int waterLevel = 0;         // 0-100
  friend constexpr bool operator==(const Sound&, const Sound&) = default;
};

// A raised floor along a whole wall. Doors in that wall open onto it.
struct Gallery {
  Heading side = Heading::north;
  int depth = 4, level = 4;
  friend constexpr bool operator==(const Gallery&, const Gallery&) = default;
};

// Something to stand on, above the floor. If it hangs, there is room to walk under it.
struct Platform {
  Box mass;
  bool parapet = false;  // along every edge that does not lead on
  friend constexpr bool operator==(const Platform&, const Platform&) = default;
};

// Open steps inside a space, always climbing forward and solid underneath.
struct Flight {
  Leg leg;
  int width = 2;
  friend constexpr bool operator==(const Flight&, const Flight&) = default;
};

// A space without a ceiling, standing in a still sea.
struct OpenAir {
  bool dawn = false;  // otherwise an even gray
  bool rain = false;  // only ever out of the gray
  Heading sun = Heading::east;
  std::array<int, 4> walls{};  // the height of each, by heading
  std::vector<Box> monoliths;  // far away, rising from the sea
  friend bool operator==(const OpenAir&, const OpenAir&) = default;
};

// How the concrete was poured, and what the years did to it.
enum class Formwork { boards, uprightBoards, panels };
struct Casting {
  Formwork formwork = Formwork::boards;
  int damp = 20;  // 0-100
  friend constexpr bool operator==(const Casting&, const Casting&) = default;
};

// The interior spans from the origin to `size`. You always enter through the south wall.
struct Space {
  Seed seed;
  Journey journey;
  Vec size;
  Pose entry;  // on the inner face of the south wall
  std::optional<Stair> arrival;
  std::vector<Exit> exits;
  std::optional<OpenAir> openAir;
  std::optional<Gallery> gallery;
  std::vector<Platform> platforms;  // the gallery's first, if there is one
  std::vector<Flight> flights;
  std::vector<Box> columns;
  std::vector<Box> beams;           // along the tops of columns
  std::vector<Box> pools;           // sunk one module below the floor
  std::optional<Box> fallingWater;  // a sheet, with no thickness
  std::optional<Placed> feature;
  Light light;
  std::optional<Light> accent;  // only ever on the feature
  Sound sound;
  Casting casting;
  friend bool operator==(const Space&, const Space&) = default;
};

inline constexpr int wallThickness = 1;
inline constexpr int stairWidth = 1;      // every stair is thin, between spaces and inside
inline constexpr int headroom = 3;        // what it takes to walk under something
inline constexpr int clearOfWalls = 6;    // floor between a wall and what stands inside
inline constexpr Range sphereDiameter{150, 300};  // in centimetres
inline constexpr int seaLevel = -8;       // below the floor of a space in the open

Node beginDream(Seed);
Space generate(const Node&);
Node follow(const Space&, std::size_t exit);

Box interiorOf(const Space&);
Box hallOf(const Space&);                   // the interior, less the gallery
int floorAt(const Space&, Heading side);    // the level of the doors in a wall
int wallHeight(const Space&, Heading side);
Box solidOf(const Flight&);                 // its steps, as one box
std::vector<Box> stairVolumesOf(const Space&);
std::vector<Box> doorwaysOf(const Space&);  // the holes through the walls

}  // namespace concrete
