#include "Database/PackageManifest.hpp"

#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <iterator>
#include <source_location>

namespace {
namespace fs = std::filesystem;
using Json = nlohmann::ordered_json;

void require(bool passed, std::source_location location = std::source_location::current()) {
  if (!passed) {
    std::fprintf(stderr, "Package test failed at %s:%u\n", location.file_name(), location.line());
    std::exit(EXIT_FAILURE);
  }
}

std::string read(const fs::path& path) {
  std::ifstream file(path, std::ios::binary);
  require(file.is_open());
  return {std::istreambuf_iterator<char>(file), {}};
}

void write(const fs::path& path, const std::string& bytes) {
  std::ofstream file(path, std::ios::binary);
  file << bytes;
  file.close();
  require(file.good());
}
} // namespace

int main(int argc, char** argv) {
  if (argc != 2) {
    return 2;
  }

  std::error_code ec;
  const auto directory = fs::path(argv[1]) / ("package-test-" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
  require(fs::create_directories(directory, ec));
  const auto path = directory / "package.json";
  ProjectFiles::PackageManifest package;
  require(package.open(path) && !package.exists() && package.document() == Json::object());
  Json candidate = {{"name", "test-project"}, {"main", "index.html"}};
  require(package.validate(candidate));
  candidate["name"] = "";
  require(!package.save(candidate) && !package.error().empty());
  require(!fs::exists(path, ec));
  candidate["name"] = "new-project";
  write(path, "{}");
  require(!package.save(candidate) && read(path) == "{}");
  require(fs::remove(path, ec));
  require(package.save(candidate) && package.exists() && package.error().empty());
  require(read(path) == candidate.dump(4) + '\n');

  const std::string original = R"({"name":"","custom":{"data":[1,"two"]},"main":"index.html","window":{"width":816,"height":624,"legacy":true,"toolbar":false},"js-flags":"--expose-gc"})";
  write(path, original);
  require(package.open(path) && package.exists());
  candidate = package.document();
  candidate["window"]["title"] = "Village";
  candidate["window"]["min_width"] = 400;
  candidate["nodejs"] = true;
  candidate["chromium-args"] = "--disable-pinch";
  require(package.save(candidate));
  require(read(path) == candidate.dump(4) + '\n');
  require(package.document()["custom"]["data"][1] == "two" && package.document()["window"]["legacy"] == true);
  candidate["name"] = "my-game";
  require(package.save(candidate));
  require(package.document() == candidate);
  const auto saved = read(path);

  for (const auto& invalid : Json::parse(R"([null,[],{"name":""},{"name":"Bad name"},{"name":2},{"main":"  "},{"main":false},{"window":1},{"nodejs":"true"},{"version":1},{"chromium-args":[]},
    {"window":{"width":0}},{"window":{"height":"624"}},{"window":{"height":1.5}},{"window":{"min_height":-1}},{"window":{"title":0}},{"window":{"frame":1}}])",
                                         nullptr, false)) {
    auto edited = candidate;
    edited.merge_patch(invalid);
    require(!package.save(edited) && !package.error().empty());
    require(read(path) == saved && package.document() == candidate);
  }

  write(path, saved + " ");
  candidate["window"]["width"] = 1024;
  require(!package.save(candidate) && read(path) == saved + " ");
  require(package.document()["window"]["width"] == 816);
  require(fs::remove(path, ec));
  require(!package.save(candidate) && !fs::exists(path, ec));
  for (const auto* contents : {"{", "null", "[]", ""}) {
    write(path, contents);
    require(!package.open(path) && !package.error().empty());
    require(!package.save(candidate) && read(path) == contents);
  }

  require(fs::remove(path, ec));
  require(package.open(path) && !package.exists());
  require(package.regenerate("Test Game", true, 1280, 720));
  require(package.document()["window"]["width"] == 1280 && package.document()["name"] == "test-game");
  require(!package.regenerate("Other", false, 816, 624));
  write(path, "broken");
  require(!package.open(path) && package.malformed());
  require(package.regenerate("Second", false, 816, 624));
  const auto backup = directory / "package.json.bak";
  require(read(backup) == "broken" && package.document()["window"]["toolbar"] == false);
  write(path, "broken again");
  require(!package.open(path) && !package.regenerate("Third", false, 816, 624));
  require(read(backup) == "broken" && read(path) == "broken again");
  require(fs::remove(backup, ec) && fs::remove(path, ec));
  require(fs::remove(directory, ec));
}
