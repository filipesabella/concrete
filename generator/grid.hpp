#pragma once
// Integer geometry on the concrete module: one unit is 0.9 m on every axis.
// x is east, y is north, z is up. Rotations are clockwise seen from above.

#include <algorithm>

namespace concrete {

inline constexpr double metresPerModule = 0.9;
inline constexpr int centimetresPerModule = 90;

struct Vec {
  int x = 0, y = 0, z = 0;
  friend constexpr bool operator==(const Vec&, const Vec&) = default;
  friend constexpr Vec operator+(Vec a, Vec b) {
    return {a.x + b.x, a.y + b.y, a.z + b.z};
  }
  friend constexpr Vec operator-(Vec a, Vec b) {
    return {a.x - b.x, a.y - b.y, a.z - b.z};
  }
  friend constexpr Vec operator*(Vec a, int k) { return {a.x * k, a.y * k, a.z * k}; }
};

// Half-open: min is inside, max is not.
struct Box {
  Vec min, max;
  friend constexpr bool operator==(const Box&, const Box&) = default;
};

constexpr Box spanning(Vec a, Vec b) {
  return {{std::min(a.x, b.x), std::min(a.y, b.y), std::min(a.z, b.z)},
          {std::max(a.x, b.x), std::max(a.y, b.y), std::max(a.z, b.z)}};
}

constexpr Vec sizeOf(const Box& b) { return b.max - b.min; }

constexpr bool intersects(const Box& a, const Box& b) {
  return a.min.x < b.max.x && b.min.x < a.max.x && a.min.y < b.max.y &&
         b.min.y < a.max.y && a.min.z < b.max.z && b.min.z < a.max.z;
}

constexpr Box inflated(const Box& b, int by) {
  return {b.min - Vec{by, by, by}, b.max + Vec{by, by, by}};
}

enum class Heading { north, east, south, west };

constexpr Heading turned(Heading h, int quarterTurns) {
  return static_cast<Heading>(((static_cast<int>(h) + quarterTurns) % 4 + 4) % 4);
}

constexpr Vec forward(Heading h) {
  switch (h) {
    case Heading::north:
      return {0, 1, 0};
    case Heading::east:
      return {1, 0, 0};
    case Heading::south:
      return {0, -1, 0};
    case Heading::west:
      return {-1, 0, 0};
  }
  return {};
}

constexpr Vec rightOf(Heading h) { return forward(turned(h, 1)); }

// A threshold: the floor corner on your left as you cross it, facing `heading`.
struct Pose {
  Vec position;
  Heading heading = Heading::north;
  friend constexpr bool operator==(const Pose&, const Pose&) = default;
};

constexpr Pose advanced(const Pose& p, int by) {
  return {p.position + forward(p.heading) * by, p.heading};
}

// The volume you enter by walking `length` forward from a threshold.
constexpr Box ahead(const Pose& p, int length, int width, int height) {
  return spanning(p.position, p.position + forward(p.heading) * length +
                                  rightOf(p.heading) * width + Vec{0, 0, height});
}

struct Transform {
  int quarterTurns = 0;
  Vec offset;
};

constexpr Vec rotated(Vec v, int quarterTurns) {
  switch ((quarterTurns % 4 + 4) % 4) {
    case 1:
      return {v.y, -v.x, v.z};
    case 2:
      return {-v.x, -v.y, v.z};
    case 3:
      return {-v.y, v.x, v.z};
    default:
      return v;
  }
}

constexpr Vec apply(const Transform& t, Vec v) {
  return rotated(v, t.quarterTurns) + t.offset;
}
constexpr Box apply(const Transform& t, const Box& b) {
  return spanning(apply(t, b.min), apply(t, b.max));
}
constexpr Pose apply(const Transform& t, const Pose& p) {
  return {apply(t, p.position), turned(p.heading, t.quarterTurns)};
}

// The transform that carries `from` onto `to`.
constexpr Transform mapping(const Pose& from, const Pose& to) {
  const int turns = static_cast<int>(to.heading) - static_cast<int>(from.heading);
  return {turns, to.position - rotated(from.position, turns)};
}

}  // namespace concrete
