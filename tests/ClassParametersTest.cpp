#include "Database/Class.hpp"
#include <cstdio>
#include <cstdlib>
#include <source_location>

namespace {
void require(bool ok, std::source_location loc = std::source_location::current()) {
  if (!ok) {
    std::fprintf(stderr, "Class serialization failed at %u\n", loc.line());
    std::exit(EXIT_FAILURE);
  }
}
} // namespace

int main() {
  using Json = nlohmann::ordered_json;
  auto params = Json::array();
  for (int i = 0; i < 8; ++i) {
    auto row = Json::array({-i});
    for (int level = 1; level <= (i == 1 ? 98 : i == 2 ? 107 : 99); ++level) {
      row.push_back(level + i * 100);
    }

    params.push_back(row);
  }

  Class record;
  from_json(Json{{"params", params}}, record);
  require(record.params()[0].front() == 1 && record.params()[0].back() == 99);
  require(Json(record)["params"] == params);
  auto values = record.params();
  values[0].front() = 34;
  values[1].back() = 440;
  record.setParams(values);
  params[0][1] = 34;
  params[1].push_back(440);
  require(Json(record)["params"] == params);
  record.setExpParam(-1, 10);
  record.setExpParam(4, 11);
  require(record.expParams() == std::array<int, 4>{});
}
