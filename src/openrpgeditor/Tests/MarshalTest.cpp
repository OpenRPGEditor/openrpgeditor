#include "rubymarshal/Marshal.hpp"

#include <array>
#include <cstdio>
#include <cstdlib>
#include <source_location>

namespace {
void check(bool result, std::source_location where = std::source_location::current()) {
  if (!result) {
    std::fprintf(stderr, "Marshal check failed at line %u\n", where.line());
    std::exit(1);
  }
}
} // namespace

int main() {
  using namespace rubymarshal;
  constexpr uint8_t sample[]{4, 8, '[', 10, 'i', 250, 'i', 255, 0, 'I', '"', 6, 'a', 6, ':', 6, 'E', 'T', '@', 6, '@', 0};
  const auto document = read(sample);
  check(bool(document));
  const auto& items = document.values[document.root].entries;
  check(items.size() == 5 && items[2] == items[3] && items[4] == document.root);
  check(document.values[items[0]].number == -1 && document.values[items[1]].number == -256);
  check(document.values[items[2]].attributes.size() == 2);
  for (size_t i = 0; i < sizeof(sample); ++i)
    check(!read(std::span(sample).first(i)));
  constexpr uint8_t object[]{4, 8, 'o', ':', 6, 'X', 6, ';', 0, '@', 0};
  const auto graph = read(object);
  check(graph && graph.values[graph.root].name == "X" && graph.values[graph.root].entries.back() == graph.root);
  constexpr uint8_t badLink[]{4, 8, '@', 0};
  constexpr uint8_t oversized[]{4, 8, '[', 4, 255, 255, 255, 255};
  check(!read(badLink) && !read(oversized));
  std::array<uint8_t, 200> deep{};
  deep.fill('I');
  deep[0] = 4;
  deep[1] = 8;
  check(!read(deep));
}
