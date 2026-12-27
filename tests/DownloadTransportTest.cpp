#include "Editor/App/Managers/DownloadTransport.hpp"
#include "Editor/App/Managers/DownloadTransportPriv.hpp"
#include "glacier/util/Math.hpp"

#include <array>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <format>
#include <iostream>
#include <memory>
#include <span>
#include <stop_token>
#include <string>
#include <string_view>
#include <system_error>
#include <utility>
#include <vector>

#if ORE_NWJS_DOWNLOADS
#include <archive.h>
#include <archive_entry.h>
#include <openssl/evp.h>
#endif

namespace {
namespace fs = std::filesystem;
namespace download = editor::download;
using download::Architecture;
using download::Edition;
using download::Error;
using download::Package;
using download::Phase;
using download::Platform;

bool validation() {
  Package package{.version = "0.120.0", .platform = Platform::Linux, .architecture = Architecture::X64, .edition = Edition::Runtime};
  if (!download::valid(package)) {
    return false;
  }

  package.edition = Edition::SDK;
  if (!download::valid(package) || download::message(Error::Network).empty() || !download::message(Error::None).empty()) {
    return false;
  }

  const std::stop_source stop;
  stop.request_stop();
  if (download::install(package, {}, stop.get_token(), {}).phase != Phase::Cancelled) {
    return false;
  }

#if !ORE_NWJS_DOWNLOADS
  if (download::available() || download::catalog({}).code != Error::Unavailable || download::install(package, {}, {}, {}).code != Error::Unavailable) {
    return false;
  }
#endif
  for (const auto* version : {"", "0", "0.1", "0.1.2.3", "v0.120.0", "../0.120.0", "0.1.2/", "0.-1.0", "0.-0.1", "1.02.3", "0.1.3-beta", "0.1.2?alt", "999999999999999.1.3"}) {
    package.version = version;
    if (download::valid(package)) {
      return false;
    }
  }

  return true;
}

#if ORE_NWJS_DOWNLOADS
struct Folder {
  fs::path root;

  explicit Folder(fs::path path)
  : root(std::move(path)) {}

  Folder(const Folder&) = delete;
  Folder(Folder&&) = delete;
  Folder& operator=(const Folder&) = delete;
  Folder& operator=(Folder&&) = delete;

  ~Folder() {
    if (!root.empty()) {
      std::error_code error;
      fs::remove_all(root, error);
    }
  }
};

struct Entry {
  std::string path;
  std::string link;
  bool hard{};
};

std::vector<char> makeArchive(const std::string& prefix, const std::vector<Entry>& entries, bool zip) {
  const std::unique_ptr<archive, decltype(&archive_write_free)> writer(archive_write_new(), archive_write_free);
  if (!writer || (zip ? archive_write_set_format_zip(writer.get()) : archive_write_set_format_pax_restricted(writer.get())) != ARCHIVE_OK ||
      (!zip && archive_write_add_filter_gzip(writer.get()) != ARCHIVE_OK)) {
    return {};
  }

  std::vector<char> bytes(65536);
  std::size_t used{};
  if (archive_write_open_memory(writer.get(), bytes.data(), bytes.size(), &used) != ARCHIVE_OK) {
    return {};
  }

  for (const auto& item : entries) {
    const std::unique_ptr<archive_entry, decltype(&archive_entry_free)> entry(archive_entry_new(), archive_entry_free);
    const auto name = prefix + "/" + item.path;
    archive_entry_set_pathname(entry.get(), name.c_str());
    archive_entry_set_perm(entry.get(), 06755);
    archive_entry_set_filetype(entry.get(), item.link.empty() || item.hard ? AE_IFREG : AE_IFLNK);
    archive_entry_set_size(entry.get(), item.link.empty() ? 4 : 0);
    if (item.hard) {
      archive_entry_set_hardlink(entry.get(), item.link.c_str());
    } else if (!item.link.empty()) {
      archive_entry_set_symlink(entry.get(), item.link.c_str());
    }

    if (archive_write_header(writer.get(), entry.get()) != ARCHIVE_OK || (item.link.empty() && archive_write_data(writer.get(), "test", 4) != 4)) {
      return {};
    }
  }

  if (archive_write_close(writer.get()) != ARCHIVE_OK) {
    return {};
  }

  bytes.resize(used);
  return bytes;
}

std::string digest(std::span<const char> bytes) {
  std::array<unsigned char, 32> hash{};
  if (EVP_Digest(bytes.data(), bytes.size(), hash.data(), nullptr, EVP_sha256(), nullptr) != 1) {
    return {};
  }

  std::string sum;
  for (const auto byte : hash) {
    sum += std::format("{:02x}", byte);
  }

  return sum;
}

struct Release {
  Package package{.version = "0.120.0"};
  std::string prefix{"nwjs-v0.120.0-linux-x64"};
  std::string path{"v0.120.0/linux/x64/runtime"};
  std::string program{"nw"};
  std::string suffix{".tar.gz"};
};

struct Fixture {
  fs::path versions;
  Release release;
  std::vector<char> bytes;
  std::string manifest;
  std::uint64_t advertised{};
  unsigned requests{};
  std::stop_source stop;
  std::vector<Phase> phases;

  Fixture(fs::path folder, const Release& selected, const std::vector<Entry>& entries)
  : versions(std::move(folder))
  , release(selected)
  , bytes(makeArchive(selected.prefix, entries, selected.suffix == ".zip"))
  , manifest(digest(bytes) + "  " + release.prefix + release.suffix + "\r\n")
  , advertised(bytes.size()) {}

  [[nodiscard]] fs::path target() const {
    return versions / release.path;
  }

  download::Result run(const download::Report& observe = {}) {
    const auto fetch = [&](const std::string& url, const std::stop_token& token, const download::detail::Receive& receive) {
      ++requests;
      constexpr std::string_view base = "https://dl.nwjs.io/v0.120.0/";
      if (!url.starts_with(base) || token.stop_requested() || bytes.empty()) {
        return Error::Network;
      }

      const auto file = std::string_view(url).substr(base.size());
      if (file == "SHASUMS256.txt") {
        return receive(manifest, manifest.size());
      }

      if (file != release.prefix + release.suffix) {
        return Error::Network;
      }

      auto input = std::span{bytes};
      while (!input.empty() && !token.stop_requested()) {
        const auto size = glacier::util::min<std::size_t>(53, input.size());
        const auto code = receive(input.first(size), advertised);
        if (code != Error::None) {
          return code;
        }

        input = input.subspan(size);
      }

      return Error::None;
    };
    const auto report = [&](download::Progress status) {
      if (phases.empty() || phases.back() != status.phase) {
        phases.push_back(status.phase);
      }

      if (observe) {
        observe(status);
      }
    };
    return download::detail::install(release.package, versions, stop.get_token(), report, fetch);
  }

  [[nodiscard]] bool clean() const {
    std::error_code error;
    const auto parent = target().parent_path();
    return fs::is_empty(parent, error) && !error;
  }
};

bool install(const fs::path& root, const Release& release, std::vector<Entry> entries = {}) {
  entries.push_back({.path = release.program});
  Fixture fixture(root, release, entries);
  const auto result = fixture.run();
  std::error_code error;
  const auto program = fixture.target() / release.program;
  if (result.phase != Phase::Installed || result.code != Error::None || fixture.requests != 2 || fixture.phases != std::vector{Phase::Downloading, Phase::Verifying, Phase::Extracting} ||
      fs::file_size(program, error) != 4 || error) {
    std::cerr << "Install failure " << release.prefix << ' ' << download::message(result.code) << '\n';
    return false;
  }

#ifndef _WIN32
  const auto permissions = fs::status(program, error).permissions();
  if (error || (permissions & fs::perms::owner_exec) == fs::perms::none || (permissions & fs::perms::set_uid) != fs::perms::none) {
    return false;
  }
#endif
  return fixture.run().code == Error::AlreadyInstalled && fixture.requests == 2;
}

bool packages(const fs::path& root) {
  if (!install(root, {}) || !install(root, {
                                               .package = {.version = "0.120.0", .platform = Platform::Windows, .architecture = Architecture::IA32, .edition = Edition::SDK},
                                               .prefix = "nwjs-sdk-v0.120.0-win-ia32",
                                               .path = "v0.120.0/win/ia32/sdk",
                                               .program = "nw.exe",
                                               .suffix = ".zip",
                                           })) {
    return false;
  }

#ifndef _WIN32
  return install(root,
                 {
                     .package = {.version = "0.120.0", .platform = Platform::MacOS, .architecture = Architecture::Arm64},
                     .prefix = "nwjs-v0.120.0-osx-arm64",
                     .path = "v0.120.0/osx/arm64/runtime",
                     .program = "nwjs.app/Contents/MacOS/nwjs",
                     .suffix = ".zip",
                 },
                 {{.path = "Framework/Versions/1/Engine"}, {.path = "Framework/Versions/Current", .link = "1"}, {.path = "Framework/Engine", .link = "Versions/Current/Engine"}});
#else
  return true;
#endif
}

bool corrupted(const fs::path& root) {
  Fixture sample(root, {}, {{.path = "nw"}});
  const auto valid = sample.manifest;
  for (const auto& manifest : {std::string{}, valid + valid, valid.substr(1), std::format("{}ignored\n{}", valid, valid), valid.substr(0, 66) + "other.tar.gz\n"}) {
    sample.manifest = manifest;
    if (sample.run().code != Error::Checksum || !sample.clean()) {
      return false;
    }
  }

  sample.manifest = valid;
  sample.advertised = 1024ULL * 1024 * 1024;
  if (sample.run().code != Error::TooLarge || !sample.clean()) {
    return false;
  }

  sample.advertised = 0;
  sample.bytes.front() = 'X';
  return sample.run().code == Error::Checksum && sample.clean();
}

bool unsafe(const fs::path& root) {
  const std::array bad{
      Entry{.path = "../escape"},
      Entry{.path = "/escape"},
      Entry{.path = "dir/../../escape"},
      Entry{.path = "C:/escape"},
      Entry{.path = R"(..\escape)"},
      Entry{.path = "nw:stream"},
      Entry{.path = "CON.txt"},
      Entry{.path = "link", .link = "../../escape"},
      Entry{.path = "absolute", .link = "/etc"},
      Entry{.path = "hard", .link = "nw", .hard = true},
  };
  for (const auto& entry : bad) {
    Fixture sample(root, {}, {{.path = "nw"}, entry});
    const auto result = sample.run();
    if (result.code != Error::Archive || !sample.clean()) {
      std::cerr << "Archive rejection failure for " << entry.path << ' ' << download::message(result.code) << '\n';
      return false;
    }
  }

  Fixture incomplete(root, {}, {{.path = "old-nw"}});
  return incomplete.run().code == Error::MissingExecutable && incomplete.clean();
}

bool interrupted(const fs::path& root) {
  for (const auto phase : {Phase::Downloading, Phase::Verifying, Phase::Extracting}) {
    Fixture sample(root, {}, {{.path = "nw"}});
    const auto result = sample.run([&](const auto& status) {
      if (status.phase == phase) {
        sample.stop.request_stop();
      }
    });
    if (result.phase != Phase::Cancelled || !sample.clean()) {
      return false;
    }
  }

  Fixture competing(root, {}, {{.path = "nw"}});
  std::error_code error;
  const auto result = competing.run([&](const auto& status) {
    if (status.phase == Phase::Extracting) {
      fs::create_directory(competing.target(), error);
    }
  });
  return !error && result.code == Error::AlreadyInstalled && fs::is_empty(competing.target(), error);
}

bool catalog() {
  constexpr std::string_view releases = R"({"versions":[
  {"version":"v0.99.0","files":["linux-x64","linux-x64","unsupported"],"flavors":["normal","sdk"]},
  {"version":"v0.99.0","files":["linux-x64"],"flavors":["sdk"]},
  {"version":"v0.120.0","files":["osx-arm64","osx-ia32",null,17],"flavors":["sdk","bogus"]},
  {"version":"v0.130.1-beta","files":["win-x64"],"flavors":["normal"]},
  {"version":"v0.31.9","files":["win-x64"],"flavors":["normal"]},
  {"version":"v../1","files":["win-x64"],"flavors":["normal"]},
  {"version":10,"files":"bad","flavors":[]},null]})";
  const auto read = [](std::string_view text, std::uint64_t size = 0) {
    return download::detail::catalog({}, [&](const std::string& url, const std::stop_token& token, const download::detail::Receive& receive) {
      if (url != "https://nwjs.io/versions.json" || token.stop_requested()) {
        return Error::Network;
      }

      return receive(text, size);
    });
  };
  const std::vector expected{
      Package{.version = "0.120.0", .platform = Platform::MacOS, .architecture = Architecture::Arm64, .edition = Edition::SDK},
      Package{.version = "0.99.0", .platform = Platform::Linux, .architecture = Architecture::X64, .edition = Edition::Runtime},
      Package{.version = "0.99.0", .platform = Platform::Linux, .architecture = Architecture::X64, .edition = Edition::SDK},
  };
  const auto result = read(releases);
  if (result.code != Error::None || result.packages != expected || read(releases, 4ULL * 1024 * 1024).code != Error::TooLarge) {
    return false;
  }

  for (const auto* invalid : {"", "bad", "null", "[]", "{}", R"({"versions":[{}]})", R"({"versions":[]})"}) {
    if (read(invalid).code != Error::Network) {
      return false;
    }
  }

  const std::stop_source stop;
  stop.request_stop();
  return download::catalog(stop.get_token()).packages.empty();
}

bool offline() {
  std::error_code error;
  const auto root = fs::current_path(error) / std::format("download-test-{}", std::chrono::steady_clock::now().time_since_epoch().count());
  if (error || !fs::create_directory(root, error)) {
    return false;
  }

  const Folder fresh{root};
  if (!download::available() || !catalog() || !packages(root / "packages") || !corrupted(root / "checksum") || !unsafe(root / "unsafe") || !interrupted(root / "stopped")) {
    return false;
  }

#ifndef _WIN32
  fs::create_directory(root / "other", error);
  fs::create_directory_symlink(root / "other", root / "versions", error);
  Fixture linked(root / "versions", {}, {{.path = "nw"}});
  return !error && linked.run().code == Error::Storage && linked.requests == 0 && fs::is_empty(root / "other", error);
#else
  return true;
#endif
}
#endif
} // namespace

int main() {
  if (!validation()) {
    std::cerr << "NW.js package validation failed.\n";
    return 1;
  }

#if ORE_NWJS_DOWNLOADS
  if (!offline()) {
    std::cerr << "Offline NW.js installation checks failed.\n";
    return 1;
  }
#endif
  return 0;
}
