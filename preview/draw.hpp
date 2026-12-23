#pragma once
#include <cstdint>
#include <string>
#include <vector>

#include "space.hpp"

namespace concrete {

struct Visit {
  Space space;
  std::size_t taken;  // the exit walked through to reach the next visit
};

std::string drawDream(std::uint64_t seed, const std::vector<Visit>&);

}  // namespace concrete
