#ifndef ORE_DOWNLOAD_TRANSPORT_HPP
#define ORE_DOWNLOAD_TRANSPORT_HPP

#include <cstdint>
#include <filesystem>
#include <functional>
#include <stop_token>
#include <string>
#include <vector>

namespace editor::download {
enum class Platform : std::uint8_t {
  Linux,
  Windows,
  MacOS,
};

enum class Architecture : std::uint8_t {
  X64,
  IA32,
  Arm64,
};

enum class Edition : std::uint8_t {
  Runtime,
  SDK,
};

struct Package {
  std::string version;
  Platform platform{};
  Architecture architecture{};
  Edition edition{};
  bool operator==(const Package&) const = default;
};

enum class Phase : std::uint8_t {
  Queued,
  Downloading,
  Verifying,
  Extracting,
  Installed,
  Cancelled,
  Failed,
};

enum class Error : std::uint8_t {
  None,
  Unavailable,
  InvalidPackage,
  AlreadyInstalled,
  Storage,
  Network,
  TooLarge,
  Checksum,
  Archive,
  MissingExecutable,
};

struct Progress {
  Phase phase{};
  std::uint64_t received{};
  std::uint64_t total{};
};

struct Result {
  Phase phase{};
  std::string error;
  Error code{};
};

struct Catalog {
  std::vector<Package> packages;
  Error code{};
  std::string error;
};

using Report = std::function<void(Progress)>;

[[nodiscard]] bool available();
[[nodiscard]] bool valid(const Package& package);
[[nodiscard]] std::string message(Error code);
[[nodiscard]] Catalog catalog(const std::stop_token& stop);
[[nodiscard]] Result install(const Package& package, const std::filesystem::path& versions, const std::stop_token& stop, const Report& report);
} // namespace editor::download

#endif
