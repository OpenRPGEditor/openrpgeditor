#include "rubymarshal/Marshal.hpp"

#include <array>
#include <cstdio>
#include <cstdlib>
#include <initializer_list>
#include <source_location>

namespace {
void check(bool result, std::source_location where = std::source_location::current()) {
  if (!result) {
    std::fprintf(stderr, "Marshal check failed at line %u\n", where.line());
    std::exit(1);
  }
}

void checkMixedValues() {
  // Marshal.dump([P.new(128), P.new(-124), {x: 1.25}, T.new, -(2**32)])
  // P is a Struct with one member. T._dump returns three raw bytes.
  constexpr uint8_t data[]{
      4,   8,   '[', 10,                                     // Five array elements
      'S', ':', 6,   'P', 6,   ':', 6,   'x', 'i', 1,   128, // Struct with a class and field symbol
      'S', ';', 0,   6,   ';', 6,   'i', 255, 132,           // Same symbols by reference
      '{', 6,   ';', 6,   'f', 9,   '1', '.', '2', '5',      // Hash with a float value
      'u', ':', 6,   'T', 8,   255, 0,   1,                  // Custom binary payload
      'l', '-', 8,   0,   0,   0,   0,   1,   0              // Negative bignum
  };

  const auto document = rubymarshal::read(data);
  check(document && document.offset == sizeof(data));
  const auto& nodes = document.values;
  const auto& items = nodes[document.root].entries;
  check(items.size() == 5);
  const auto& first = nodes[items[0]];
  const auto& second = nodes[items[1]];
  check(first.kind == rubymarshal::Kind::Struct && first.name == "P" && second.name == first.name);
  check(first.entries.size() == 2 && second.entries.size() == 2);
  check(first.entries.front() == second.entries.front());
  check(nodes[first.entries.back()].number == 128 && nodes[second.entries.back()].number == -124);
  const auto& hash = nodes[items[2]];
  check(hash.kind == rubymarshal::Kind::Hash && hash.entries.size() == 2 && hash.entries.front() == first.entries.front());
  const auto& number = nodes[hash.entries.back()];
  check(number.kind == rubymarshal::Kind::Float && number.bytes == "1.25");
  const auto& custom = nodes[items[3]];
  check(custom.kind == rubymarshal::Kind::UserData && custom.name == "T" && custom.bytes == std::string("\xff\0\1", 3));
  const auto& large = nodes[items[4]];
  check(large.kind == rubymarshal::Kind::Bignum && large.number == -1 && large.bytes == std::string("\0\0\0\0\1\0", 6));
  for (size_t length = 0; length < sizeof(data); ++length) {
    const auto truncated = rubymarshal::read(std::span(data).first(length));
    check(!truncated && truncated.values.empty() && !truncated.error.empty() && truncated.offset <= length);
  }
}

void checkRepeatedReferences() {
  // The array contains 65536 links to itself, with no duplicated nodes.
  std::vector<uint8_t> data{4, 8, '[', 3, 0, 0, 1};
  for (size_t i = 0; i < 65536; ++i) {
    data.push_back('@');
    data.push_back(0);
  }

  const auto graph = rubymarshal::read(data);
  check(graph && graph.values.size() == 1 && graph.values.front().entries.size() == 65536);
  for (const auto child : graph.values.front().entries) {
    check(child == graph.root);
  }

  data.back() = 6;
  const auto invalid = rubymarshal::read(data);
  check(!invalid && invalid.values.empty() && invalid.offset == data.size());
}

void checkInvalidInput() {
  const auto reject = [](std::initializer_list<uint8_t> data) {
    const auto result = rubymarshal::read(std::span(data));
    check(!result && !result.error.empty() && result.values.empty() && result.offset <= data.size());
  };

  reject({4, 7, '0'});
  reject({4, 8, '0', 'T'});
  reject({4, 8, 'l', '?', 0});
  reject({4, 8, 'l', '+', 6, 0});
  reject({4, 8, 'o', '"', 6, 'X', 0});
  reject({4, 8, 'I', '0', 6, 'T'});
  reject({4, 8, '[', 7, ':', 6, 'x', '@', 6});
  reject({4, 8, '[', 7, '"', 6, 'x', ';', 0});
  reject({4, 8, '"', 250});
  reject({4, 8, 'i', 4, 0, 0, 0});
  reject({4, 8, '?'});

  std::vector<uint8_t> oversizedName{4, 8, 'o', ':', 2, 1, 4};
  oversizedName.insert(oversizedName.end(), 1025, 'A');
  oversizedName.push_back(0);
  check(!rubymarshal::read(oversizedName));

  // A million array elements plus the array itself exceeds the item budget.
  std::vector<uint8_t> oversizedArray{4, 8, '[', 3, 0x40, 0x42, 0x0f};
  oversizedArray.insert(oversizedArray.end(), 1'000'000, '0');
  check(!rubymarshal::read(oversizedArray));
}

} // namespace

int main() {
  checkMixedValues();
  checkRepeatedReferences();
  checkInvalidInput();
  constexpr uint8_t sample[]{4, 8, '[', 10, 'i', 250, 'i', 255, 0, 'I', '"', 6, 'a', 6, ':', 6, 'E', 'T', '@', 6, '@', 0};
  const auto document = rubymarshal::read(sample);
  check(bool(document));
  const auto& items = document.values[document.root].entries;
  check(items.size() == 5 && items[2] == items[3] && items[4] == document.root);
  check(document.values[items[0]].number == -1 && document.values[items[1]].number == -256);
  check(document.values[items[2]].attributes.size() == 2);
  for (size_t i = 0; i < sizeof(sample); ++i) {
    check(!rubymarshal::read(std::span(sample).first(i)));
  }

  constexpr uint8_t object[]{4, 8, 'o', ':', 6, 'X', 6, ';', 0, '@', 0};
  const auto graph = rubymarshal::read(object);
  check(graph && graph.values[graph.root].name == "X" && graph.values[graph.root].entries.back() == graph.root);
  constexpr uint8_t badLink[]{4, 8, '@', 0};
  constexpr uint8_t oversized[]{4, 8, '[', 4, 255, 255, 255, 255};
  check(!rubymarshal::read(badLink) && !rubymarshal::read(oversized));
  std::array<uint8_t, 200> deep{};
  deep.fill('I');
  deep[0] = 4;
  deep[1] = 8;
  check(!rubymarshal::read(deep));
}
