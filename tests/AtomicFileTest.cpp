#include "Utils/AtomicFile.hpp"
#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <source_location>

namespace {
namespace fs = std::filesystem;
using namespace rpgm;

void check(bool passed, std::source_location line = std::source_location::current()) {
  if (!passed) {
    std::fprintf(stderr, "Atomic save check failed at line %u\n", line.line());
    std::exit(1);
  }
}

std::string read(const fs::path& path) {
  std::ifstream input(path, std::ios::binary);
  return {std::istreambuf_iterator<char>(input), {}};
}

void stage(const fs::path& root) {
  const auto file = root / "Map001.json";
  check(writeFileAtomic(file, "before", AtomicFile::Mode::Create));
  check(!writeFileAtomic(file, "overwrite", AtomicFile::Mode::Create));
  {
    AtomicFile failed(file);
    check(!failed.stage([](std::ofstream& out) {
      out << "partial";
      out.setstate(std::ios::badbit);
    }));
    check(!failed.commit() && read(file) == "before");
  }
  {
    AtomicFile collision(file);
    check(collision.stage("unexpected"));
    check(writeFileAtomic(file, "external"));
    check(!collision.commit() && read(file) == "external");
  }
  AtomicFile changed(file);
  AtomicFile created(root / "package.json");
  AtomicFile discarded(root / "Actors.json");
  check(changed.stage("edited") && created.stage("created") && discarded.stage("discard"));
  check(findPendingSaves(root).empty());
  std::_Exit(0); // Simulate a process dying before any replacement.
}

void recover(const fs::path& root) {
  std::error_code ec;
  auto saves = findPendingSaves(root);
  check(saves.size() == 3);
  std::ranges::sort(saves, {}, &PendingSave::destination);
  const auto& drop = saves[0];
  const auto& edited = saves[1];
  const auto& created = saves[2];
  check(edited.destination == root / "Map001.json" && read(edited.destination) == "external");
  check(!recoverSave({root / "other", edited.record}));
  check(discardSave(drop) && !fs::exists(drop.destination, ec));
  check(!recoverSave(drop));
  std::ofstream(edited.destination) << "changed";
  check(!recoverSave(edited) && !discardSave(edited));
  check(read(edited.destination) == "changed" && findPendingSaves(root).size() == 1);
  std::ofstream(edited.destination) << "external";
  auto temporary = edited.record;
  temporary.replace_extension(".tmp");
  std::ofstream(temporary) << "edited!";
  check(!recoverSave(edited) && read(edited.destination) == "external");
  std::ofstream(temporary) << "edited";
  check(recoverSave(edited) && read(edited.destination) == "edited" && !recoverSave(edited));
  std::ofstream(created.destination) << "concurrent";
  check(!recoverSave(created) && read(created.destination) == "concurrent");
  check(fs::remove(created.destination, ec));
  check(recoverSave(created) && read(created.destination) == "created");
  check(findPendingSaves(root).empty());
  check(std::distance(fs::directory_iterator(root, ec), fs::directory_iterator{}) == 2);
  const auto link = root / "link.json";
  fs::create_symlink(edited.destination, link, ec);
  if (!ec)
    check(!writeFileAtomic(link, "ignored") && read(edited.destination) == "edited");
  check(!writeFileAtomic(root, "directory"));
}
} // namespace

int main(int argc, char** argv) {
  if (argc != 3)
    return 2;
  if (std::string_view(argv[1]) == "stage")
    stage(argv[2]);
  recover(argv[2]);
}
