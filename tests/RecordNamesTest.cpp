#include "Editor/Database/RecordNames.hpp"
#include <chrono>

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
