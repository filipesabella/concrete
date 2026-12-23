#include "journey.hpp"

namespace concrete {
namespace {

using Weights = std::array<int, moodCount>;

// Rows: where you are. Columns: quiet, melancholic, vast, sacred, uneasy, violent.
// Violence is only ever reached through unease, and always gives way to calm.
constexpr std::array<Weights, moodCount> transitions{{
    {12, 42, 18, 8, 20, 0},   // quiet
    {35, 12, 22, 11, 20, 0},  // melancholic
    {45, 35, 0, 5, 15, 0},    // vast
    {50, 40, 10, 0, 0, 0},    // sacred
    {25, 20, 10, 0, 15, 30},  // uneasy
    {70, 30, 0, 0, 0, 0},     // violent
}};

constexpr std::size_t at(Mood m) { return static_cast<std::size_t>(m); }

Weights allowedMoods(const Journey& from) {
  Weights weights = transitions[at(from.mood)];
  const auto forbidIf = [&](bool condition, Mood m) {
    if (condition) weights[at(m)] = 0;
  };
  forbidIf(from.inARow >= longestRun, from.mood);
  forbidIf(from.depth < 2, Mood::uneasy);
  forbidIf(from.sinceVast + 1 < vastGap, Mood::vast);
  forbidIf(from.sinceSacred + 1 < sacredGap || from.sinceFeature + 1 < featureGap,
           Mood::sacred);
  forbidIf(from.sinceViolent + 1 < violentGap, Mood::violent);
  return weights;
}

Feature chooseFeature(const Journey& from, Mood mood, Seed seed) {
  if (mood == Mood::sacred) return Feature::altar;
  if (mood == Mood::violent || from.sinceFeature + 1 < featureGap) return Feature::none;
  if (!chance(seed / "appears", 35)) return Feature::none;
  const Feature chosen = chance(seed / "kind", 50) ? Feature::painting : Feature::chair;
  if (chosen != from.lastFeature) return chosen;
  return chosen == Feature::chair ? Feature::painting : Feature::chair;
}

// Only in spaces that would hold nothing, and never right after another feature.
bool chooseSphere(const Journey& from, Mood mood, Feature feature, Seed seed) {
  const bool canBe = feature == Feature::none && mood != Mood::violent &&
                     from.sinceFeature > 0 && from.sinceSphere + 1 >= sphereGap;
  return canBe && chance(seed, 35);
}

// Gloom and fear are never happy. About one space in seven is.
bool chooseHappy(Mood mood, Seed seed) {
  const bool canBe = mood == Mood::quiet || mood == Mood::vast || mood == Mood::sacred;
  return canBe && chance(seed, 33);
}

}  // namespace

Journey beginJourney(Seed seed) {
  return {.mood = chance(seed / "mood", 50) ? Mood::quiet : Mood::melancholic};
}

Journey nextJourney(const Journey& from, Seed seed) {
  const auto mood = static_cast<Mood>(weighted(seed / "mood", allowedMoods(from)));
  const Feature feature = chooseFeature(from, mood, seed / "feature");
  const bool sphere = chooseSphere(from, mood, feature, seed / "sphere");
  const auto since = [](bool now, int before) { return now ? 0 : before + 1; };
  return {
      .mood = mood,
      .happy = chooseHappy(mood, seed / "happy"),
      .feature = sphere ? Feature::sphere : feature,
      .lastFeature = feature == Feature::none ? from.lastFeature : feature,
      .depth = from.depth + 1,
      .inARow = mood == from.mood ? from.inARow + 1 : 1,
      .sinceFeature = since(feature != Feature::none, from.sinceFeature),
      .sinceSacred = since(mood == Mood::sacred, from.sinceSacred),
      .sinceVast = since(mood == Mood::vast, from.sinceVast),
      .sinceViolent = since(mood == Mood::violent, from.sinceViolent),
      .sinceSphere = since(sphere, from.sinceSphere),
  };
}

}  // namespace concrete
