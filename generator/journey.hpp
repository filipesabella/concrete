#pragma once
// The first layer: what kind of space comes next, given what was seen recently.

#include "random.hpp"

namespace concrete {

enum class Mood { quiet, melancholic, vast, sacred, uneasy, violent };
inline constexpr std::size_t moodCount = 6;

enum class Feature { none, painting, chair, altar, sphere };

// Everything the dream remembers. Small and fixed-size, however far you walk.
struct Journey {
  Mood mood = Mood::quiet;
  bool happy = false;  // daylight, often dawn; the stair that leads here is lit warmly
  Feature feature = Feature::none;
  Feature lastFeature = Feature::none;
  int depth = 0;
  int inARow = 1;  // spaces with this mood, including this one
  // Spaces since each rare thing; 0 means it is in this space.
  int sinceFeature = 0, sinceSacred = 0, sinceVast = 0, sinceViolent = 0;
  int sinceSphere = 0;  // on its own: `sinceFeature` and `lastFeature` pass over spheres
  friend constexpr bool operator==(const Journey&, const Journey&) = default;
};

inline constexpr int featureGap = 4, sacredGap = 12, vastGap = 4, violentGap = 10;
inline constexpr int sphereGap = 5;
inline constexpr int longestRun = 2;

Journey beginJourney(Seed);
Journey nextJourney(const Journey&, Seed);

}  // namespace concrete
