#pragma once
// Stateless randomness. A seed is a value, and every decision derives its own named
// seed (`seed / "columns" / 3`), so adding a decision never changes the others.
// Nothing here uses std:: distributions: their results differ between compilers.

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string_view>
#include <utility>

namespace concrete {

constexpr std::uint64_t mixed(std::uint64_t v) {  // splitmix64
  v += 0x9e3779b97f4a7c15ull;
  v = (v ^ (v >> 30)) * 0xbf58476d1ce4e5b9ull;
  v = (v ^ (v >> 27)) * 0x94d049bb133111ebull;
  return v ^ (v >> 31);
}

struct Seed {
  std::uint64_t value = 0;
  friend constexpr bool operator==(const Seed&, const Seed&) = default;

  friend constexpr Seed operator/(Seed s, std::string_view label) {
    std::uint64_t hash = 0xcbf29ce484222325ull;  // FNV-1a
    for (const char c : label) {
      hash = (hash ^ static_cast<unsigned char>(c)) * 0x100000001b3ull;
    }
    return {mixed(s.value ^ hash)};
  }
  friend constexpr Seed operator/(Seed s, int index) {
    return {mixed(mixed(s.value) + static_cast<std::uint64_t>(index))};
  }
};

struct Range {
  int low = 0, high = 0;  // both inclusive
};

constexpr int between(Seed s, Range r) {
  const auto span = static_cast<std::uint64_t>(std::max(0, r.high - r.low)) + 1;
  return r.low + static_cast<int>(mixed(s.value) % span);
}

constexpr bool chance(Seed s, int percent) { return between(s, {0, 99}) < percent; }

// Picks an index in proportion to its weight. Returns 0 if every weight is zero.
template <std::size_t N>
constexpr std::size_t weighted(Seed s, const std::array<int, N>& weights) {
  int total = 0;
  for (const int w : weights) total += w;
  int roll = between(s, {0, total - 1});
  for (std::size_t i = 0; i < N; ++i) {
    if (roll < weights[i]) return i;
    roll -= weights[i];
  }
  return 0;
}

template <class T, std::size_t N>
constexpr std::array<T, N> shuffled(Seed s, std::array<T, N> items) {
  for (std::size_t i = N; i > 1; --i) {
    const int last = static_cast<int>(i) - 1;
    std::swap(items[i - 1],
              items[static_cast<std::size_t>(between(s / last, {0, last}))]);
  }
  return items;
}

// Calls `attempt(0..count-1)` until one returns an engaged optional.
template <class F>
constexpr auto firstOf(int count, F attempt) -> decltype(attempt(0)) {
  for (int i = 0; i < count; ++i) {
    if (auto found = attempt(i)) return found;
  }
  return std::nullopt;
}

}  // namespace concrete
