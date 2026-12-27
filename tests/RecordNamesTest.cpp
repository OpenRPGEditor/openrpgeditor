#include "Editor/Database/RecordNames.hpp"
#include "Database/RecordNames.hpp"
#include <chrono>
#include <cstdint>
#include <limits>

namespace {
namespace fs = std::filesystem;
using Json = nlohmann::ordered_json;

struct Temporary {
  fs::path path;

  ~Temporary() {
    std::error_code ec;
    fs::remove(path, ec);
  }
};
} // namespace

int main(int argc, char** argv) {
  using editor::readRecordNames;
  const rpgm::RecordNames original{{7, "Flame"}};
  auto names = original;
  for (const Json& id : {Json(std::numeric_limits<std::uint64_t>::max()), Json(std::numeric_limits<std::int64_t>::min()), Json(4294967303ULL)}) {
    const auto rows = Json::array({nullptr, {{"id", 33}, {"name", "First"}}, {{"id", id}, {"name", "Overflow"}}});
    if (rpgm::indexRecordNames(&rows, names) || names != original) {
      return 8;
    }
  }

  const auto boundary = std::numeric_limits<int>::max();
  const auto valid = Json::array({nullptr, {{"id", boundary}, {"name", "Last"}}, {{"id", 7}, {"name", "First"}}, {{"id", 7}, {"name", "Duplicate"}}});
  if (!rpgm::indexRecordNames(&valid, names) || names != rpgm::RecordNames{{boundary, "Last"}, {7, "First"}}) {
    return 9;
  }

  std::error_code ec;
  const auto path = fs::temp_directory_path(ec) / ("ore-records-" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()) + ".json");
  if (ec || !readRecordNames(path).is_null()) {
    return 1;
  }

  {
    std::ofstream output(path, std::ios::binary | std::ios::noreplace);
    if (!output) {
      return 2;
    }

    output << R"([null,{"id":37,"list":[{"id":5,"name":"nested"}],"name":"日本語","extra":{}},null,"label",{"name":"\uE036"},{"id":false,"name":3},{}])";
  }

  Temporary cleanup{path};
  const auto expected = Json::parse(R"([null,{"id":37,"name":"日本語"},null,"label",{"name":"\uE036"},{"id":false,"name":3},{}])", nullptr, false);
  if (readRecordNames(path) != expected) {
    return 3;
  }

  for (const auto* text : {"{}", R"([{"id":1},{"list":[1,]}])", R"([{"name":"A"},{"id":)", R"([{"name":"A"}] false)"}) {
    std::ofstream(path) << text;
    if (!readRecordNames(path).is_null()) {
      return 4;
    }
  }

  std::ofstream(path, std::ios::binary) << "[]" << '\0' << "[]";
  if (!readRecordNames(path).is_null()) {
    return 5;
  }

  for (int i = 1; i < argc; ++i) {
    auto full = Json::parse(std::ifstream(argv[i]), nullptr, false);
    if (!full.is_array()) {
      return 6;
    }

    for (auto& row : full) {
      if (!row.is_object()) {
        continue;
      }

      for (auto it = row.begin(); it != row.end();) {
        if (it.key() == "id" || it.key() == "name") {
          ++it;
        } else {
          it = row.erase(it);
        }
      }
    }

    if (readRecordNames(argv[i]) != full) {
      return 7;
    }
  }
}
