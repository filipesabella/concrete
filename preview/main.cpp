#include <charconv>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <optional>

#include "draw.hpp"
#include "walk.hpp"

using namespace concrete;

namespace {

template <class T>
std::optional<T> parsed(const char* text) {
  T value{};
  const char* end = text + std::strlen(text);
  const auto [stopped, error] = std::from_chars(text, end, value);
  return error == std::errc{} && stopped == end ? std::optional{value} : std::nullopt;
}

std::vector<Visit> walk(Seed seed, int count) {
  std::vector<Visit> visits;
  Node node = beginDream(seed);
  for (int i = 0; i < count; ++i) {
    const Space space = generate(node);
    const std::size_t exit = wanderingExit(seed, i, space);
    node = follow(space, exit);
    visits.push_back({space, exit});
  }
  return visits;
}

}  // namespace

int main(int argc, char** argv) {
  const auto seed = argc == 4 ? parsed<std::uint64_t>(argv[1]) : std::nullopt;
  const auto count = argc == 4 ? parsed<int>(argv[2]) : std::nullopt;
  if (!seed || !count || *count < 1) {
    std::fputs("usage: preview-dream <seed> <number of spaces> <output.html>\n", stderr);
    return 2;
  }
  std::ofstream file(argv[3], std::ios::trunc);
  file << drawDream(*seed, walk({*seed}, *count));
  file.close();
  if (!file) {
    std::fprintf(stderr, "could not write %s\n", argv[3]);
    return 1;
  }
  std::printf("%s\n", argv[3]);
}
