// One live walk per WebAssembly instance. Positions use generator coordinates (cm).
#include <string>

#include "blocks.hpp"
#include "draw.hpp"
#include "walk.hpp"

namespace {
using namespace concrete;
using std::string;
using std::to_string;

Seed dream;
Walk walk;
// The seed reproduces the default route. Only keep exits from the first
// detour onwards, including any crossings beyond the direct-jump limit.
std::vector<unsigned> via;
string output;

void rememberExit(std::size_t exit) {
  const int step = int(walk.behind.size());
  if (!via.empty() || step >= 999 || exit != wanderingExit(dream, step, walk.space))
    via.push_back(unsigned(exit + 1));
}

template <class T>
string triple(T v) {
  return "[" + to_string(v.x) + "," + to_string(v.y) + "," + to_string(v.z) + "]";
}

string bounds(Box b) { return "\"min\":" + triple(b.min) + ",\"max\":" + triple(b.max); }

template <class T, class F>
string list(const std::vector<T>& items, F encode) {
  string out = "[";
  for (const auto& item : items) {
    if (out.size() > 1) out += ',';
    out += encode(item);
  }
  return out + "]";
}

string blocks(const Blocks& b) {
  string out = "{\"form\":" + to_string(int(b.casting.formwork)) +
               ",\"damp\":" + to_string(b.casting.damp) +
               ",\"floor\":" + to_string(b.floor.value_or(0));
  out += ",\"solid\":" + list(b.solid, [](const Block& block) {
           return "{" + bounds(block.box) +
                  ",\"finish\":" + to_string(int(block.finish)) +
                  ",\"chamfer\":" + to_string(int(block.chamfer)) + "}";
         });
  out += ",\"barriers\":" +
         list(b.barriers, [](Box box) { return "{" + bounds(box) + "}"; });
  out += ",\"glows\":" + list(b.glows, [](const Glow& g) {
           return "{" + bounds(g.box) + ",\"towards\":" + triple(g.towards) +
                  ",\"kelvin\":" + to_string(g.kelvin) +
                  ",\"strength\":" + to_string(g.strength) + "}";
         });
  if (b.ball) {
    const Ball& ball = *b.ball;
    out += ",\"ball\":{\"centre\":" + triple(ball.centre) +
           ",\"radius\":" + to_string(ball.radius);
    if (ball.dripping) {
      out += ",\"dripping\":{\"from\":" + to_string(ball.dripping->from) +
             ",\"water\":" + to_string(ball.dripping->water) + "}";
    }
    out += "}";
  }
  if (b.sky) {
    const Sky& sky = *b.sky;
    out += ",\"sky\":{\"dawn\":" + string(sky.dawn ? "true" : "false") +
           ",\"sun\":" + triple(sky.sun) + ",\"strength\":" + to_string(sky.strength);
    if (sky.rain) {
      const Rain& r = *sky.rain;
      out += ",\"rain\":{" + bounds(r.room) + ",\"shelter\":{" + bounds(r.shelter) +
             "},\"walls\":[";
      for (int h = 0; h < 4; ++h) out += (h ? "," : "") + to_string(r.walls[h]);
      out += "]}";
    }
    out += "}";
  }
  return out + "}";
}
}  // namespace

// Strings are borrowed until the next call that produces a string.
extern "C" {
void begin(std::uint64_t seed, int room) {
  dream = {seed};
  via.clear();
  walk = wander(dream, room - 1);
}

void takeExit(unsigned number) {
  const auto exit = number && number <= walk.space.exits.size()
                        ? number - 1
                        : wanderingExit(dream, int(walk.behind.size()), walk.space);
  rememberExit(exit);
  walk = onward(walk, exit);
}

bool crossStair(double x, double y, double z) {
  auto next = crossed(walk, {x, y, z});
  if (!next) return false;
  if (next->behind.size() < walk.behind.size()) {
    if (!via.empty()) via.pop_back();
  } else {
    for (std::size_t i = 0; i < walk.space.exits.size(); ++i) {
      if (walk.space.exits[i].seed == next->here.node.seed) {
        rememberExit(i);
        break;
      }
    }
  }
  walk = std::move(*next);
  return true;
}

double stairDepth(double x, double y, double z) { return depthInStair(walk, {x, y, z}); }

const char* scene() {
  const auto transform = inCentimetres(walk.here.toWorld);
  const auto& s = walk.space;
  output = "{\"room\":" + to_string(walk.behind.size() + 1) +
           ",\"via\":" + list(via, [](unsigned n) { return to_string(n); }) +
           ",\"entrance\":" + triple(entrance(walk)) +
           ",\"heading\":" + to_string(int(entranceHeading(walk))) + ",\"bounds\":{" +
           bounds(apply(transform, inCentimetres(interiorOf(s)))) + "}" +
           ",\"space\":" + blocks(apply(transform, blocksOf(s))) + ",\"doorways\":" +
           list(doorwaysOf(s),
                [&](Box door) {
                  return "{" + bounds(apply(transform, inCentimetres(door))) + "}";
                }) +
           ",\"stairs\":" + list(stairsAround(walk), [](const Stair& stair) {
             return blocks(blocksOf(stair));
           });
  if (s.feature)
    output +=
        ",\"feature\":{" + bounds(apply(transform, inCentimetres(s.feature->box))) + "}";
  output += "}";
  return output.c_str();
}

const char* waypoints(bool climb) {
  const auto exit = wanderingExit(dream, int(walk.behind.size()), walk.space);
  output = list(route(walk, exit, climb), triple<Point>);
  return output.c_str();
}

const char* plans(std::uint64_t seed, int count) {
  output = drawDream(seed, count);
  return output.c_str();
}
}
