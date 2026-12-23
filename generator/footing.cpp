#include "footing.hpp"

#include <algorithm>
#include <span>

namespace concrete {
namespace {

// One flat map per level, true where someone can stand.
struct Footing {
  Vec size;
  std::vector<int> levels;
  std::vector<char> free;

  std::size_t areaOfLevel() const { return static_cast<std::size_t>(size.x * size.y); }
  int levelIndex(int z) const {
    const auto found = std::ranges::find(levels, z);
    return found == levels.end() ? -1 : static_cast<int>(found - levels.begin());
  }
  std::optional<std::size_t> index(const Vec& v) const {
    const int level = levelIndex(v.z);
    if (level < 0 || v.x < 0 || v.y < 0 || v.x >= size.x || v.y >= size.y) return {};
    return static_cast<std::size_t>(level) * areaOfLevel() +
           static_cast<std::size_t>(v.y * size.x + v.x);
  }
  bool isFree(const Vec& v) const {
    const auto at = index(v);
    return at && free[*at];
  }
};

void mark(Footing& f, std::size_t level, const Box& b, bool isFree) {
  for (int y = std::max(0, b.min.y); y < std::min(f.size.y, b.max.y); ++y) {
    for (int x = std::max(0, b.min.x); x < std::min(f.size.x, b.max.x); ++x) {
      f.free[level * f.areaOfLevel() + static_cast<std::size_t>(y * f.size.x + x)] =
          isFree;
    }
  }
}

Footing footingOf(const Space& s) {
  Footing f{s.size, {0}, {}};
  for (const Platform& p : s.platforms) {
    if (f.levelIndex(p.mass.max.z) < 0) f.levels.push_back(p.mass.max.z);
  }
  f.free.assign(f.levels.size() * f.areaOfLevel(), 0);
  mark(f, 0, interiorOf(s), true);
  for (const Platform& p : s.platforms) {
    mark(f, static_cast<std::size_t>(f.levelIndex(p.mass.max.z)), p.mass, true);
  }

  const auto block = [&](const Box& b) {
    for (std::size_t i = 0; i < f.levels.size(); ++i) {
      if (b.min.z < f.levels[i] + headroom && b.max.z > f.levels[i]) mark(f, i, b, false);
    }
  };
  for (const Platform& p : s.platforms) block(p.mass);
  for (const Flight& flight : s.flights) block(solidOf(flight));
  std::ranges::for_each(s.columns, block);
  std::ranges::for_each(s.beams, block);
  if (s.feature) block(s.feature->box);
  for (const Box& pool : s.pools) mark(f, 0, pool, false);
  return f;
}

// The threshold at the head of the steps.
Pose headOf(const Flight& flight) {
  const Pose end = advanced(flight.leg.start, lengthOf(flight.leg));
  return {end.position + Vec{0, 0, flight.leg.rise}, end.heading};
}

std::vector<Vec> neighbours(const Space& s, const Vec& at) {
  std::vector<Vec> all;
  for (int h = 0; h < 4; ++h) all.push_back(at + forward(static_cast<Heading>(h)));
  for (const Flight& flight : s.flights) {
    const Pose foot = advanced(flight.leg.start, -1);
    for (int lane = 0; lane < flight.width; ++lane) {
      const Vec aside = rightOf(foot.heading) * lane;
      const Vec low = placeAt({foot.position + aside, foot.heading});
      const Vec high = placeAt(headOf(flight)) + aside;
      if (at == low) all.push_back(high);
      if (at == high) all.push_back(low);
    }
  }
  return all;
}

// For every place that leads to `to`, the next place on the way. Stops early at `from`.
std::vector<std::optional<Vec>> waysTo(const Space& s, const Footing& f, const Vec& to,
                                       const std::optional<Vec>& from) {
  std::vector<std::optional<Vec>> next(f.free.size());
  if (!f.isFree(to)) return next;
  std::vector<Vec> queue{to};
  next[*f.index(to)] = to;
  for (std::size_t i = 0; i < queue.size(); ++i) {
    const Vec at = queue[i];
    if (from && at == *from) break;
    for (const Vec& v : neighbours(s, at)) {
      if (!f.isFree(v) || next[*f.index(v)]) continue;
      next[*f.index(v)] = at;
      queue.push_back(v);
    }
  }
  return next;
}

// Floor right beside an edge that one can step off.
std::vector<Vec> landingPlaces(const Space& s, const Footing& f) {
  std::vector<Box> edges;
  for (const Platform& p : s.platforms) {
    if (!p.parapet) edges.push_back(p.mass);
  }
  for (const Flight& flight : s.flights) edges.push_back(solidOf(flight));
  std::vector<Vec> all;
  for (const Box& edge : edges) {
    for (int y = edge.min.y - 1; y <= edge.max.y; ++y) {
      for (int x = edge.min.x - 1; x <= edge.max.x; ++x) {
        if (f.isFree({x, y, 0})) all.push_back({x, y, 0});
      }
    }
  }
  return all;
}

}  // namespace

Vec placeAt(const Pose& threshold) { return ahead(threshold, 1, 1, 1).min; }

Vec topOf(const Flight& flight) { return placeAt(headOf(flight)); }

bool everyExitReachable(const Space& s) {
  const Footing f = footingOf(s);
  const auto ways = waysTo(s, f, placeAt(s.entry), std::nullopt);
  const auto reached = [&](const Vec& v) {
    const auto at = f.index(v);
    return at && ways[*at].has_value();
  };
  return std::ranges::all_of(s.exits,
                             [&](const Exit& e) {
                               return reached(placeAt(
                                   advanced(e.stair.start, -wallThickness - 1)));
                             }) &&
         std::ranges::all_of(landingPlaces(s, f), reached);
}

std::vector<Vec> placesBetween(const Space& s, const Vec& from, const Vec& to) {
  const Footing f = footingOf(s);
  if (!f.isFree(from)) return {};
  // Searched backwards, so that following it leads the right way.
  const auto ways = waysTo(s, f, to, from);
  if (!ways[*f.index(from)]) return {};
  std::vector<Vec> places{from};
  while (places.back() != to) places.push_back(*ways[*f.index(places.back())]);
  return places;
}

}  // namespace concrete
