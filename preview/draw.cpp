#include "draw.hpp"

#include <algorithm>
#include <array>
#include <cstdio>
#include <cstdlib>
#include <utility>

#include "walk.hpp"

namespace concrete {
namespace {

struct Visit {
  Space space;
  std::size_t taken;
};

constexpr std::array moodNames{"quiet",  "melancholic", "vast",
                               "sacred", "uneasy",      "violent"};
constexpr std::array featureNames{"nothing", "a painting", "a chair", "an altar",
                                  "a sphere"};
constexpr std::array lightNames{"glowing edge", "skylight", "dawn window",
                                "hanging lamp", "open sky"};

template <class E, std::size_t N>
const char* nameOf(const std::array<const char*, N>& names, E value) {
  return names[static_cast<std::size_t>(value)];
}

std::string number(double v) {
  char text[32];
  std::snprintf(text, sizeof text, "%.2f", v);
  return text;
}

std::string metres(int modules) {
  char text[32];
  std::snprintf(text, sizeof text, "%.0f m", modules * metresPerModule);
  return text;
}

// ---- Projection: a 3D box to a rectangle, with y growing downwards as SVG expects ----

struct Rect {
  double x = 0, y = 0, width = 0, height = 0;
};

using Projection = Rect (*)(const Box&);

Rect plan(const Box& b) {
  const Vec s = sizeOf(b);
  return {double(b.min.x), double(-b.max.y), double(s.x), double(s.y)};
}

// Looking west, with the entrance on the left.
Rect section(const Box& b) {
  const Vec s = sizeOf(b);
  return {double(b.min.y), double(-b.max.z), double(s.y), double(s.z)};
}

Rect grown(const Rect& r, double by) {
  return {r.x - by, r.y - by, r.width + 2 * by, r.height + 2 * by};
}

Rect together(const Rect& a, const Rect& b) {
  const double x = std::min(a.x, b.x), y = std::min(a.y, b.y);
  return {x, y, std::max(a.x + a.width, b.x + b.width) - x,
          std::max(a.y + a.height, b.y + b.height) - y};
}

// ---- SVG ----------------------------------------------------------------------------

std::string rect(const char* className, const Rect& r) {
  // Paintings and falling water have no thickness; give them enough to be seen.
  constexpr double hairline = 0.35;
  const double w = std::max(r.width, hairline), h = std::max(r.height, hairline);
  return std::string("<rect class=\"") + className + "\" x=\"" +
         number(r.x - (w - r.width) / 2) + "\" y=\"" + number(r.y - (h - r.height) / 2) +
         "\" width=\"" + number(w) + "\" height=\"" + number(h) + "\"/>";
}

std::string line(const char* className, double x1, double y1, double x2, double y2) {
  return std::string("<line class=\"") + className + "\" x1=\"" + number(x1) +
         "\" y1=\"" + number(y1) + "\" x2=\"" + number(x2) + "\" y2=\"" + number(y2) +
         "\"/>";
}

std::string svg(const Rect& view, const std::string& body) {
  constexpr double remPerModule = 0.32;
  return "<svg viewBox=\"" + number(view.x) + " " + number(view.y) + " " +
         number(view.width) + " " + number(view.height) +
         "\" style=\"width:" + number(view.width * remPerModule) + "rem\">" + body +
         "</svg>";
}

std::string stepsInPlan(const Leg& leg, int width) {
  std::string out;
  const int run = std::abs(leg.rise) * runPerRise;
  for (int i = 0; i <= run; ++i) {
    const Vec a = advanced(leg.start, leg.flatBefore + i).position;
    const Vec b = a + rightOf(leg.start.heading) * width;
    out += line("step", a.x, -a.y, b.x, -b.y);
  }
  return out;
}

std::string stepsInSection(const Leg& leg) {
  const Vec along = forward(leg.start.heading);
  if (along.y == 0) return "";
  const int run = std::abs(leg.rise) * runPerRise;
  const Vec foot = advanced(leg.start, leg.flatBefore).position;
  const Vec head = foot + along * run + Vec{0, 0, leg.rise};
  return line("step", foot.y, -foot.z, head.y, -head.z);
}

std::string drawSteps(const Leg& leg, int width, Projection project) {
  return project == plan ? stepsInPlan(leg, width) : stepsInSection(leg);
}

std::string drawStair(const Stair& s, const char* className, Projection project) {
  std::string out;
  for (const Box& v : volumesOf(s)) out += rect(className, project(v));
  for (const Leg& leg : s.legs) out += drawSteps(leg, s.width, project);
  return out;
}

std::string label(const Stair& s) {
  const Rect at = plan(s.landings[1]);
  const int rise = riseOf(s);
  return "<text x=\"" + number(at.x + at.width / 2) + "\" y=\"" +
         number(at.y + at.height / 2) + "\">" + (rise > 0 ? "↑ " : "↓ ") +
         metres(std::abs(rise)) + "</text>";
}

// A person 1.8 m tall, just inside the entrance.
std::string person(const Space& s) {
  const double y = s.entry.position.y + 1.5, floor = -s.entry.position.z;
  return "<g class=\"person\"><circle cx=\"" + number(y) + "\" cy=\"" +
         number(floor - 1.8) + "\" r=\"0.2\"/><rect x=\"" + number(y - 0.2) +
         "\" y=\"" + number(floor - 1.5) + "\" width=\"0.4\" height=\"1.5\"/></g>";
}

// Floor and walls, each wall as high as it stands.
std::string drawShell(const Space& s, Projection project) {
  const Box room = interiorOf(s);
  std::string out;
  if (!s.openAir) out = rect("wall", grown(project(room), wallThickness));
  if (s.openAir && project == section) {
    const Box floor = inflated({room.min, {room.max.x, room.max.y, 0}}, wallThickness);
    out = rect("wall", project({floor.min, {floor.max.x, floor.max.y, 0}}));
  }
  if (s.openAir) {
    const Vec size = s.size;
    const auto wall = [&](Heading side, const Box& b) {
      const int height = wallHeight(s, side);
      out += rect(height < size.z ? "wall low" : "wall",
                  project({b.min, {b.max.x, b.max.y, height}}));
    };
    if (project == plan) {
      wall(Heading::east, {{size.x, -1, 0}, {size.x + 1, size.y + 1, 0}});
      wall(Heading::west, {{-1, -1, 0}, {0, size.y + 1, 0}});
    }
    wall(Heading::north, {{-1, size.y, 0}, {size.x + 1, size.y + 1, 0}});
    wall(Heading::south, {{-1, -1, 0}, {size.x + 1, 0, 0}});
  }
  return out + rect(s.openAir ? "room open" : "room", project(room));
}

std::string drawLevels(const Space& s, Projection project) {
  std::string out;
  for (const Platform& p : s.platforms) out += rect("platform", project(p.mass));
  for (const Flight& f : s.flights) {
    if (project == plan) out += rect("flight", project(solidOf(f)));
    out += drawSteps(f.leg, f.width, project);
  }
  return out;
}

std::string draw(const Visit& visit, Projection project) {
  const Space& s = visit.space;
  const Rect room = project(interiorOf(s));
  Rect view = room;
  std::string stairs;
  const auto add = [&](const Stair& stair, const char* className) {
    for (const Box& v : volumesOf(stair)) view = together(view, project(v));
    stairs += drawStair(stair, className, project);
  };
  if (s.arrival) add(*s.arrival, "stair arrival");
  for (std::size_t i = 0; i < s.exits.size(); ++i) {
    add(s.exits[i].stair, i == visit.taken ? "stair taken" : "stair");
  }

  std::string body = stairs + drawShell(s, project);
  for (const Box& d : doorwaysOf(s)) body += rect("doorway", project(d));
  for (const Box& p : s.pools) body += rect("pool", project(p));
  body += drawLevels(s, project);
  for (const Box& c : s.columns) body += rect("column", project(c));
  for (const Box& b : s.beams) body += rect("beam", project(b));
  if (s.fallingWater) body += rect("falling-water", project(*s.fallingWater));
  if (!s.openAir) body += rect("light", project(s.light.source));
  if (s.accent) body += rect("light accent", project(s.accent->source));
  if (s.feature) {
    body += rect(s.feature->sphere ? "feature sphere" : "feature", project(s.feature->box));
  }
  if (project == plan) {
    for (const Exit& e : s.exits) body += label(e.stair);
  } else {
    body += person(s);
  }
  return svg(grown(view, 3), body);
}

std::string describe(const Visit& visit) {
  const Space& s = visit.space;
  const auto fact = [](const char* name, const std::string& value) {
    return std::string("<dt>") + name + "</dt><dd>" + value + "</dd>";
  };
  const std::string water = s.fallingWater    ? "pool and falling water"
                            : s.pools.empty() ? "none"
                                              : "still pool";
  const std::string thump =
      s.sound.thumpEverySeconds
          ? ", thump every " + std::to_string(s.sound.thumpEverySeconds) + "&nbsp;s"
          : "";
  const std::string levels = s.gallery             ? "a gallery"
                             : s.platforms.empty() ? "none"
                                                   : "something to climb";
  const std::string sky = !s.openAir ? "" : s.openAir->dawn   ? ", at dawn"
                          : s.openAir->rain ? ", raining"
                                            : ", gray";
  std::string onward;
  for (std::size_t i = 0; i < s.exits.size(); ++i) {
    onward += (i == 0 ? "" : ", ") +
              std::string(nameOf(moodNames, s.exits[i].journey.mood)) +
              (i == visit.taken ? " (taken)" : "");
  }
  return "<dl>" +
         fact("size", metres(s.size.x) + " × " + metres(s.size.y) + ", " +
                          metres(s.size.z) + " high") +
         fact("light", std::string(nameOf(lightNames, s.light.kind)) + ", " +
                           std::to_string(s.light.strength) + "%" + sky) +
         fact("levels", levels) +
         fact("water", water) + fact("holds", nameOf(featureNames, s.journey.feature)) +
         fact("sound", "hum at " + std::to_string(s.sound.humHertz) + " Hz" + thump) +
         fact("leads to", onward) + "</dl>";
}

std::string figure(const char* caption, const std::string& drawing) {
  return std::string("<figure>") + drawing + "<figcaption>" + caption +
         "</figcaption></figure>";
}

constexpr const char* style = R"css(
:root { color-scheme: dark; }
body { margin: 0; padding: 2rem; background: oklch(0.17 0.004 250);
  color: oklch(0.8 0.005 250); font: 1rem/1.5 system-ui, sans-serif; }
h1, h2 { font-weight: 400; margin: 0; }
h2 { font-size: 1.25rem; }
header { margin-bottom: 2rem; }
.legend { display: flex; flex-wrap: wrap; gap: 0.5rem 1.5rem; margin: 0.75rem 0 0;
  padding: 0; list-style: none; font-size: 0.875rem; }
.legend i { display: inline-block; width: 0.8em; height: 0.8em; margin-right: 0.5em; }
.space { display: grid; grid-template-columns: 17rem 1fr; gap: 2rem;
  padding: 2rem 0; border-top: 0.0625rem solid oklch(0.3 0.005 250); }
@media (max-width: 46rem) {
  body { padding: 1.25rem; }
  .space { grid-template-columns: 1fr; }
}
.drawings { display: flex; flex-wrap: wrap; gap: 2rem; align-items: flex-end; }
dl { display: grid; grid-template-columns: auto 1fr; gap: 0.25rem 1rem;
  font-size: 0.875rem; }
dt, figcaption { color: oklch(0.62 0.005 250); }
dd { margin: 0; }
figure { margin: 0; max-width: 100%; }
figcaption { font-size: 0.8125rem; margin-top: 0.5rem; }
svg { display: block; max-width: 100%; height: auto; }
.wall { fill: oklch(0.42 0.005 250); }
.low { fill: oklch(0.32 0.005 250); }
.room { fill: oklch(0.24 0.004 250); }
.open { fill: oklch(0.36 0.02 250); }
.platform { fill: oklch(0.48 0.03 150); fill-opacity: 0.75; }
.flight { fill: oklch(0.38 0.03 150); }
.beam { fill: oklch(0.6 0.005 250); fill-opacity: 0.4; }
.doorway { fill: oklch(0.3 0.004 250); }
.stair { fill: oklch(0.21 0.004 250); stroke: oklch(0.36 0.005 250); stroke-width: 0.1; }
.arrival { fill: oklch(0.27 0.03 250); }
.taken { fill: oklch(0.33 0.05 60); }
.step { stroke: oklch(0.5 0.005 250); stroke-width: 0.1; }
.column { fill: oklch(0.55 0.005 250); }
.pool { fill: oklch(0.42 0.07 235); }
.falling-water { fill: oklch(0.78 0.08 225); }
.feature { fill: oklch(0.62 0.16 30); }
.sphere { rx: 50%; }
.light { fill: oklch(0.93 0.09 95); }
.person { fill: oklch(0.95 0 0); }
text { fill: oklch(0.85 0.005 250); font-size: 2px; text-anchor: middle;
  dominant-baseline: middle; }
)css";

std::string legend() {
  constexpr std::array items{
      std::array{"arrival", "0.27 0.03 250", "way in"},
      std::array{"taken", "0.33 0.05 60", "way taken"},
      std::array{"column", "0.55 0.005 250", "column"},
      std::array{"platform", "0.48 0.03 150", "raised floor"},
      std::array{"open", "0.36 0.02 250", "in the open"},
      std::array{"pool", "0.42 0.07 235", "water"},
      std::array{"falling", "0.78 0.08 225", "falling water"},
      std::array{"light", "0.93 0.09 95", "light"},
      std::array{"feature", "0.62 0.16 30", "feature"},
  };
  std::string out = "<ul class=\"legend\">";
  for (const auto& item : items) {
    out += std::string("<li><i style=\"background:oklch(") + item[1] + ")\"></i>" +
           item[2] + "</li>";
  }
  return out + "</ul>";
}

}  // namespace

std::string drawDream(std::uint64_t seed, int count) {
  const std::string title = "Dream " + std::to_string(seed);
  std::string out =
      "<!DOCTYPE html><html lang=\"en\"><meta charset=\"utf-8\">"
      "<meta name=\"viewport\" content=\"width=device-width, initial-scale=1\"><title>" +
      title + "</title><style>" + style + "</style><header><h1>" + title + "</h1>" +
      legend() + "</header>";
  Node node = beginDream({seed});
  for (int i = 0; i < count; ++i) {
    Space space = generate(node);
    const auto exit = wanderingExit({seed}, i, space);
    node = follow(space, exit);
    const Visit visit{std::move(space), exit};
    const Space& s = visit.space;
    out += "<section class=\"space\"><div><h2>" + std::to_string(i + 1) + ". " +
           nameOf(moodNames, s.journey.mood) + "</h2>" + describe(visit) +
           "</div><div class=\"drawings\">" + figure("plan", draw(visit, plan)) +
           figure("section, looking west", draw(visit, section)) + "</div></section>\n";
  }
  return out + "</html>\n";
}

}  // namespace concrete
