#include "Editor/App/Managers/DownloadTransport.hpp"
#include "Editor/App/Managers/DownloadTransportPriv.hpp"
#include "glacier/core/Translation.hpp"

#include <array>
#include <charconv>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <optional>
#include <stop_token>
#include <string>
#include <string_view>
#include <system_error>

#if ORE_NWJS_DOWNLOADS
#include <algorithm>
#include <archive.h>
#include <archive_entry.h>
#include <bit>
#include <curl/curl.h>
#include <curl/easy.h>
#include <curl/system.h>
#include <format>
#include <fstream>
#include <functional>
#include <ios>
#include <iterator>
#include <limits>
#include <map>
#include <memory>
#include <nlohmann/json.hpp>
#include <nlohmann/json_fwd.hpp>
#include <openssl/evp.h>
#include <openssl/rand.h>
#include <span>
#include <utility>
#include <vector>

#ifdef _WIN32
#include <windows.h>
#elifdef __linux__
#include <fcntl.h>
#include <linux/fs.h>
#include <sys/syscall.h>
#include <unistd.h>
#elifdef __APPLE__
#include <stdio.h>
#endif
#ifndef _WIN32
#include <sys/stat.h>
#endif
#endif

namespace editor::download {
namespace fs = std::filesystem;

namespace {
Result failure(Error code) {
  return {.phase = Phase::Failed, .error = {}, .code = code};
}

Result cancelled() {
  return {.phase = Phase::Cancelled, .error = {}};
}

using Version = std::array<int, 3>;

std::optional<Version> versionParts(std::string_view version) {
  Version numbers{};
  for (std::size_t index = 0; index < numbers.size(); ++index) {
    const auto end = version.find('.');
    const auto part = version.substr(0, end);
    if (part.empty() || part.front() == '-' || (part.size() > 1 && part.front() == '0') || (end == std::string_view::npos) != (index + 1 == numbers.size())) {
      return {};
    }

    const auto* first = part.data();
    const auto* last = first + part.size();
    const auto parsed = std::from_chars(first, last, numbers.at(index));
    if (parsed.ec != std::errc{} || parsed.ptr != last) {
      return {};
    }

    version.remove_prefix(end == std::string_view::npos ? version.size() : end + 1);
  }

  return numbers;
}

#if ORE_NWJS_DOWNLOADS
constexpr std::uint64_t MAX_MANIFEST = 2ULL * 1024 * 1024;
constexpr std::uint64_t MAX_ARCHIVE = 768ULL * 1024 * 1024;
constexpr std::uint64_t MAX_EXPANDED = 3ULL * 1024 * 1024 * 1024;
constexpr unsigned MAX_ENTRIES = 100000;
using Digest = std::array<unsigned char, 32>;

struct System {
  std::string_view name;
  std::string_view program;
  std::string_view suffix;
};

constexpr std::array SYSTEMS{
    System{.name = "linux", .program = "nw", .suffix = ".tar.gz"},
    System{.name = "win", .program = "nw.exe", .suffix = ".zip"},
    System{.name = "osx", .program = "nwjs.app/Contents/MacOS/nwjs", .suffix = ".zip"},
};
constexpr std::array<std::string_view, 3> ARCHITECTURES{"x64", "ia32", "arm64"};
constexpr std::array<std::string_view, 2> FLAVORS{"normal", "sdk"};

struct Transfer {
  std::stop_token stop;
  const detail::Receive* receive{};
  std::uint64_t total{};
  Error error{};
};

int progress(void* user, curl_off_t total, [[maybe_unused]] curl_off_t received, [[maybe_unused]] curl_off_t uploadSize, [[maybe_unused]] curl_off_t sent) {
  auto& transfer = *static_cast<Transfer*>(user);
  transfer.total = total > 0 ? static_cast<std::uint64_t>(total) : 0;
  return transfer.stop.stop_requested() ? 1 : 0;
}

std::size_t receive(char* bytes, std::size_t size, std::size_t count, void* user) {
  auto& transfer = *static_cast<Transfer*>(user);
  if (transfer.stop.stop_requested() || size == 0 || count > std::numeric_limits<std::size_t>::max() / size) {
    return 0;
  }

  const auto length = size * count;
  transfer.error = (*transfer.receive)({bytes, length}, transfer.total);
  return transfer.error == Error::None ? length : 0;
}

Error fetch(const std::string& url, const std::stop_token& stop, const detail::Receive& sink) {
  static const bool ready = curl_global_init(CURL_GLOBAL_DEFAULT) == CURLE_OK;
  if (!ready) {
    return Error::Unavailable;
  }

  // The callback context must outlive curl_easy_cleanup.
  Transfer transfer{.stop = stop, .receive = &sink};
  const std::unique_ptr<CURL, decltype(&curl_easy_cleanup)> handle(curl_easy_init(), curl_easy_cleanup);
  auto* request = handle.get();
  // The official release host redirects to dl.node-webkit.org. Every hop
  // must use HTTPS, including the one that supplies the checksum manifest.
  if (request == nullptr || curl_easy_setopt(request, CURLOPT_URL, url.c_str()) != CURLE_OK || curl_easy_setopt(request, CURLOPT_PROTOCOLS_STR, "https") != CURLE_OK ||
      curl_easy_setopt(request, CURLOPT_REDIR_PROTOCOLS_STR, "https") != CURLE_OK || curl_easy_setopt(request, CURLOPT_FOLLOWLOCATION, 1L) != CURLE_OK ||
      curl_easy_setopt(request, CURLOPT_MAXREDIRS, 4L) != CURLE_OK || curl_easy_setopt(request, CURLOPT_SSL_VERIFYPEER, 1L) != CURLE_OK ||
      curl_easy_setopt(request, CURLOPT_SSL_VERIFYHOST, 2L) != CURLE_OK || curl_easy_setopt(request, CURLOPT_FAILONERROR, 1L) != CURLE_OK ||
      curl_easy_setopt(request, CURLOPT_NOSIGNAL, 1L) != CURLE_OK || curl_easy_setopt(request, CURLOPT_CONNECTTIMEOUT, 15L) != CURLE_OK ||
      curl_easy_setopt(request, CURLOPT_TIMEOUT, 3600L) != CURLE_OK || curl_easy_setopt(request, CURLOPT_LOW_SPEED_LIMIT, 128L) != CURLE_OK ||
      curl_easy_setopt(request, CURLOPT_LOW_SPEED_TIME, 45L) != CURLE_OK || curl_easy_setopt(request, CURLOPT_MAXFILESIZE_LARGE, static_cast<curl_off_t>(MAX_ARCHIVE)) != CURLE_OK ||
      curl_easy_setopt(request, CURLOPT_WRITEFUNCTION, receive) != CURLE_OK || curl_easy_setopt(request, CURLOPT_WRITEDATA, &transfer) != CURLE_OK ||
      curl_easy_setopt(request, CURLOPT_NOPROGRESS, 0L) != CURLE_OK || curl_easy_setopt(request, CURLOPT_XFERINFOFUNCTION, progress) != CURLE_OK ||
      curl_easy_setopt(request, CURLOPT_XFERINFODATA, &transfer) != CURLE_OK) {
    return Error::Unavailable;
  }

  const auto status = curl_easy_perform(request);
  if (transfer.error != Error::None) {
    return transfer.error;
  }

  if (status == CURLE_FILESIZE_EXCEEDED) {
    return Error::TooLarge;
  }

  long response{};
  return status == CURLE_OK && curl_easy_getinfo(request, CURLINFO_RESPONSE_CODE, &response) == CURLE_OK && response == 200 ? Error::None : Error::Network;
}

Error readText(const std::string& url, const detail::Fetch& request, const std::stop_token& stop, std::string& text) {
  return request(url, stop, [&](std::span<const char> bytes, std::uint64_t total) {
    if (total > MAX_MANIFEST || bytes.size() > MAX_MANIFEST - text.size()) {
      return Error::TooLarge;
    }

    text.append(bytes.data(), bytes.size());
    return Error::None;
  });
}

bool contains(const nlohmann::ordered_json& entries, std::string_view expected) {
  return std::ranges::any_of(entries, [expected](const nlohmann::ordered_json& entry) {
    return entry.is_string() && entry.get_ref<const std::string&>() == expected;
  });
}

// Build package names from known components only. Catalog strings never
// supply download URLs or file paths.
void addPackages(const nlohmann::ordered_json& release, std::map<Version, std::vector<Package>, std::greater<>>& versions) {
  const auto label = release.find("version");
  const auto files = release.find("files");
  const auto editions = release.find("flavors");
  if (label == release.end() || !label->is_string() || files == release.end() || !files->is_array() || editions == release.end() || !editions->is_array()) {
    return;
  }

  const auto& name = label->get_ref<const std::string&>();
  if (!name.starts_with('v')) {
    return;
  }

  const auto text = name.substr(1);
  const auto version = versionParts(text);
  // Earlier releases have no official SHA-256 manifest.
  if (!version || *version < Version{0, 32, 0}) {
    return;
  }

  for (std::size_t platform = 0; platform < SYSTEMS.size(); ++platform) {
    for (std::size_t arch = 0; arch < ARCHITECTURES.size(); ++arch) {
      const auto target = std::format("{}-{}", SYSTEMS.at(platform).name, ARCHITECTURES.at(arch));
      if (!contains(*files, target)) {
        continue;
      }

      for (std::size_t edition = 0; edition < FLAVORS.size(); ++edition) {
        if (!contains(*editions, FLAVORS.at(edition))) {
          continue;
        }

        Package package{.version = text, .platform = static_cast<Platform>(platform), .architecture = static_cast<Architecture>(arch), .edition = static_cast<Edition>(edition)};
        auto& packages = versions[*version];
        if (valid(package) && std::ranges::find(packages, package) == packages.end()) {
          packages.push_back(std::move(package));
        }
      }
    }
  }
}

// Only the exact release filename can select a digest. Reject duplicate
// entries even when both hashes match.
std::optional<Digest> checksum(std::string_view manifest, std::string_view filename) {
  std::optional<Digest> selected;
  while (!manifest.empty()) {
    const auto end = manifest.find('\n');
    auto line = manifest.substr(0, end);
    manifest.remove_prefix(end == std::string_view::npos ? manifest.size() : end + 1);
    if (line.ends_with('\r')) {
      line.remove_suffix(1);
    }

    if (line.size() <= 66 || line.substr(66) != filename) {
      continue;
    }

    if (selected || (line.substr(64, 2) != "  " && line.substr(64, 2) != " *")) {
      return {};
    }

    Digest digest{};
    for (auto& byte : digest) {
      const auto* first = line.data();
      const auto* next = first + 2;
      const auto parsed = std::from_chars(first, next, byte, 16);
      if (parsed.ec != std::errc{} || parsed.ptr != next) {
        return {};
      }

      line.remove_prefix(2);
    }

    selected = digest;
  }

  return selected;
}

Error downloadFile(const std::string& url, const fs::path& file, const detail::Fetch& request, const std::stop_token& stop, const Report& report) {
  std::ofstream output(file, std::ios::binary | std::ios::noreplace);
  if (!output) {
    return Error::Storage;
  }

  std::uint64_t received{};
  const auto error = request(url, stop, [&](std::span<const char> chunk, std::uint64_t total) {
    if (total > MAX_ARCHIVE || chunk.size() > MAX_ARCHIVE - received) {
      return Error::TooLarge;
    }

    if (!output.write(chunk.data(), static_cast<std::streamsize>(chunk.size()))) {
      return Error::Storage;
    }

    received += chunk.size();
    if (report) {
      report({.phase = Phase::Downloading, .received = received, .total = total});
    }

    return Error::None;
  });
  output.close();
  return output ? error : Error::Storage;
}

Error verify(const fs::path& file, const Digest& expected, const std::stop_token& stop, const Report& report) {
  std::ifstream input(file, std::ios::binary);
  const std::unique_ptr<EVP_MD_CTX, decltype(&EVP_MD_CTX_free)> digest(EVP_MD_CTX_new(), EVP_MD_CTX_free);
  if (!digest || EVP_DigestInit_ex(digest.get(), EVP_sha256(), nullptr) != 1) {
    return Error::Unavailable;
  }

  std::error_code error;
  const auto size = fs::file_size(file, error);
  if (error || !input) {
    return Error::Storage;
  }

  std::array<char, 65536> buffer{};
  std::uint64_t verified{};
  while (!stop.stop_requested() && input) {
    input.read(buffer.data(), static_cast<std::streamsize>(buffer.size()));
    const auto count = static_cast<std::size_t>(input.gcount());
    if (EVP_DigestUpdate(digest.get(), buffer.data(), count) != 1) {
      return Error::Checksum;
    }

    verified += count;
    if (report) {
      report({.phase = Phase::Verifying, .received = verified, .total = size});
    }
  }

  if (!input.eof() || verified != size) {
    return Error::Storage;
  }

  Digest actual{};
  return EVP_DigestFinal_ex(digest.get(), actual.data(), nullptr) == 1 && expected == actual ? Error::None : Error::Checksum;
}

bool regularDirectory(const fs::path& path) {
  std::error_code error;
  const bool directory = fs::is_directory(fs::symlink_status(path, error));
#ifdef _WIN32
  const auto attributes = GetFileAttributesW(path.c_str());
  return directory && attributes != INVALID_FILE_ATTRIBUTES && (attributes & FILE_ATTRIBUTE_REPARSE_POINT) == 0;
#else
  return directory;
#endif
}

struct Workspace {
  fs::path root;

  Workspace() = default;
  Workspace(const Workspace&) = delete;
  Workspace(Workspace&&) = delete;
  Workspace& operator=(const Workspace&) = delete;
  Workspace& operator=(Workspace&&) = delete;

  ~Workspace() {
    if (!root.empty()) {
      std::error_code error;
      fs::remove_all(root, error);
    }
  }

  bool create(const fs::path& directory) {
    std::array<unsigned char, 8> nonce{};
    if (RAND_bytes(nonce.data(), static_cast<int>(nonce.size())) != 1) {
      return false;
    }

    const auto path = directory / std::format(".nwjs-{:016x}", std::bit_cast<std::uint64_t>(nonce));
#ifdef _WIN32
    if (CreateDirectoryW(path.c_str(), nullptr) == FALSE) {
#else
    if (::mkdir(path.c_str(), 0700) != 0) {
#endif
      return false;
    }

    root = path;
    return true;
  }
};

bool publish(const fs::path& directory, const fs::path& target) {
#ifdef _WIN32
  return MoveFileExW(directory.c_str(), target.c_str(), MOVEFILE_WRITE_THROUGH) != FALSE;
#elif defined(__linux__) && defined(SYS_renameat2)
  return ::syscall(SYS_renameat2, AT_FDCWD, directory.c_str(), AT_FDCWD, target.c_str(), RENAME_NOREPLACE) == 0;
#elifdef __APPLE__
  return ::renamex_np(directory.c_str(), target.c_str(), RENAME_EXCL) == 0;
#else
  return false;
#endif
}

// Every name comes from the archive, including directory and link names.
// Apply the Windows restrictions on all hosts to keep packages portable.
bool safeName(std::string_view name) {
  if (name.empty() || name == "." || name == ".." || name.ends_with('.') || name.ends_with(' ') || name.find_first_of("<>:\"\\|?*") != std::string_view::npos ||
      std::ranges::any_of(name, [](unsigned char character) {
        return character < 32;
      })) {
    return false;
  }

  std::string stem(name.substr(0, name.find('.')));
  for (auto& character : stem) {
    if (character >= 'a' && character <= 'z') {
      character = static_cast<char>(character - 'a' + 'A');
    }
  }

  const bool numbered = (stem.starts_with("COM") || stem.starts_with("LPT")) && stem.size() == 4 && stem.back() >= '0' && stem.back() <= '9';
  return stem != "CON" && stem != "PRN" && stem != "AUX" && stem != "NUL" && !numbered;
}

std::optional<fs::path> relativeName(std::string_view text) {
  if (text.empty() || text.size() > 4096) {
    return {};
  }

  fs::path name;
  while (!text.empty()) {
    const auto end = text.find('/');
    const auto part = text.substr(0, end);
    if (!safeName(part)) {
      return {};
    }

    name /= fs::path(std::u8string(part.begin(), part.end()));
    text.remove_prefix(end == std::string_view::npos ? text.size() : end + 1);
  }

  return name;
}

Error unpackFile(archive* reader, archive_entry* entry, const fs::path& path, [[maybe_unused]] const fs::path& program, std::uint64_t& total, const std::stop_token& stop) {
  const auto size = archive_entry_size(entry);
  if (size < 0 || archive_entry_size_is_set(entry) == 0 || archive_entry_sparse_count(entry) != 0) {
    return Error::Archive;
  }

  if (static_cast<std::uint64_t>(size) > MAX_EXPANDED - total) {
    return Error::TooLarge;
  }

  std::ofstream output(path, std::ios::binary | std::ios::noreplace);
  if (!output) {
    return Error::Storage;
  }

  std::array<char, 65536> buffer{};
  std::int64_t remaining = size;
  while (!stop.stop_requested()) {
    const auto count = archive_read_data(reader, buffer.data(), buffer.size());
    if (count < 0 || count > remaining) {
      return Error::Archive;
    }

    if (count == 0) {
      break;
    }

    if (!output.write(buffer.data(), count)) {
      return Error::Storage;
    }

    remaining -= count;
  }

  output.close();
  if (!output || remaining != 0) {
    return Error::Archive;
  }

  total += static_cast<std::uint64_t>(size);
#ifndef _WIN32
  std::error_code error;
  const bool executable = path == program || (archive_entry_perm(entry) & 0111U) != 0;
  fs::permissions(path, executable ? fs::perms::owner_all : fs::perms::owner_read | fs::perms::owner_write, fs::perm_options::replace, error);
  if (error) {
    return Error::Storage;
  }
#endif
  return Error::None;
}

Error unpack(const fs::path& archivePath, const fs::path& folder, std::string_view prefix, const fs::path& executable, const std::stop_token& stop, const Report& report) {
  const std::unique_ptr<archive, decltype(&archive_read_free)> reader(archive_read_new(), archive_read_free);
  if (!reader || archive_read_support_filter_gzip(reader.get()) != ARCHIVE_OK || archive_read_support_format_tar(reader.get()) != ARCHIVE_OK ||
      archive_read_support_format_zip(reader.get()) != ARCHIVE_OK) {
    return Error::Unavailable;
  }

#ifdef _WIN32
  const auto opened = archive_read_open_filename_w(reader.get(), archivePath.c_str(), 65536);
#else
  const auto opened = archive_read_open_filename(reader.get(), archivePath.c_str(), 65536);
#endif
  if (opened != ARCHIVE_OK) {
    return Error::Archive;
  }

  std::error_code error;
  if (!fs::create_directory(folder, error)) {
    return Error::Storage;
  }

  const auto program = folder / executable;
  std::vector<std::pair<fs::path, fs::path>> links;
  std::uint64_t bytes{};
  unsigned entries{};
  while (!stop.stop_requested()) {
    archive_entry* entry{};
    const auto status = archive_read_next_header(reader.get(), &entry);
    if (status == ARCHIVE_EOF) {
      break;
    }

    if (status != ARCHIVE_OK || entry == nullptr || archive_entry_hardlink(entry) != nullptr || archive_entry_is_encrypted(entry) != 0) {
      return Error::Archive;
    }

    if (++entries > MAX_ENTRIES) {
      return Error::TooLarge;
    }

    const auto* name = archive_entry_pathname_utf8(entry);
    if (name == nullptr) {
      return Error::Archive;
    }

    const std::string_view item(name);
    const auto slash = item.find('/');
    const auto type = archive_entry_filetype(entry);
    if (item.substr(0, slash) != prefix) {
      return Error::Archive;
    }

    if (slash == std::string_view::npos || slash + 1 == item.size()) {
      if (type != AE_IFDIR) {
        return Error::Archive;
      }

      continue;
    }

    const auto relative = relativeName(item.substr(slash + 1));
    if (!relative) {
      return Error::Archive;
    }

    const auto target = folder / *relative;
    fs::create_directories(type == AE_IFDIR ? target : target.parent_path(), error);
    if (error) {
      return Error::Storage;
    }

    if (type == AE_IFLNK) {
      const auto* raw = archive_entry_symlink_utf8(entry);
      const auto link = raw != nullptr ? relativeName(raw) : std::nullopt;
      if (!link) {
        return Error::Archive;
      }

      links.emplace_back(target, *link);
    } else if (type == AE_IFREG) {
      const auto result = unpackFile(reader.get(), entry, target, program, bytes, stop);
      if (result != Error::None) {
        return result;
      }
    } else if (type != AE_IFDIR) {
      return Error::Archive;
    }

    if (report) {
      report({.phase = Phase::Extracting, .received = bytes});
    }
  }

  if (stop.stop_requested() || archive_read_close(reader.get()) != ARCHIVE_OK) {
    return Error::Archive;
  }

  if (!fs::is_regular_file(fs::symlink_status(program, error)) || fs::file_size(program, error) == 0 || error) {
    return Error::MissingExecutable;
  }

  // macOS frameworks use relative links. Resolve them only after all files
  // are closed so no archive member can write through a link.
  for (const auto& [path, link] : links) {
    if (stop.stop_requested()) {
      return Error::Archive;
    }

    fs::create_symlink(link, path, error);
    if (error) {
      return Error::Archive;
    }
  }

  for (const auto& link : links) {
    if (!fs::exists(link.first, error)) {
      return Error::Archive;
    }
  }

  return Error::None;
}
#endif
} // namespace

bool valid(const Package& package) {
  return package.platform >= Platform::Linux && package.platform <= Platform::MacOS && package.architecture >= Architecture::X64 && package.architecture <= Architecture::Arm64 &&
         package.edition >= Edition::Runtime && package.edition <= Edition::SDK && (package.platform != Platform::MacOS || package.architecture != Architecture::IA32) &&
         versionParts(package.version).has_value();
}

bool available() {
#if ORE_NWJS_DOWNLOADS
  return true;
#else
  return false;
#endif
}

std::string message(Error code) {
  using glacier::tr;
  switch (code) {
  case Error::None:
    return {};
  case Error::Unavailable:
    return tr("NW.js downloads are unavailable in this build.");
  case Error::InvalidPackage:
    return tr("Check the NW.js version, platform, and architecture.");
  case Error::AlreadyInstalled:
    return tr("The selected NW.js installation already exists.");
  case Error::Storage:
    return tr("Could not write the NW.js installation. Check the destination and available space.");
  case Error::Network:
    return tr("Could not retrieve NW.js release information or the selected package.");
  case Error::TooLarge:
    return tr("The NW.js package exceeds the size limit.");
  case Error::Checksum:
    return tr("Could not verify the checksum for the selected NW.js package.");
  case Error::Archive:
    return tr("The NW.js archive is damaged or contains unsafe entries.");
  case Error::MissingExecutable:
    return tr("The NW.js archive is missing the expected executable.");
  }

  return {};
}

Catalog detail::catalog(const std::stop_token& stop, [[maybe_unused]] const Fetch& request) {
  if (stop.stop_requested()) {
    return {};
  }

#if ORE_NWJS_DOWNLOADS
  std::string text;
  const auto result = readText("https://nwjs.io/versions.json", request, stop, text);
  if (stop.stop_requested()) {
    return {};
  }

  if (result != Error::None) {
    return {.packages = {}, .code = result, .error = {}};
  }

  const auto document = nlohmann::ordered_json::parse(text, nullptr, false);
  const auto releases = document.find("versions");
  if (releases == document.end() || !releases->is_array()) {
    return {.packages = {}, .code = Error::Network, .error = {}};
  }

  std::map<Version, std::vector<Package>, std::greater<>> versions;
  for (const auto& release : *releases) {
    if (stop.stop_requested()) {
      return {};
    }

    addPackages(release, versions);
  }

  Catalog catalog;
  for (auto& [version, packages] : versions) {
    catalog.packages.insert(catalog.packages.end(), std::make_move_iterator(packages.begin()), std::make_move_iterator(packages.end()));
  }

  if (catalog.packages.empty()) {
    catalog.code = Error::Network;
  }

  return catalog;
#else
  return {.packages = {}, .code = Error::Unavailable, .error = {}};
#endif
}

Catalog catalog(const std::stop_token& stop) {
#if ORE_NWJS_DOWNLOADS
  return detail::catalog(stop, fetch);
#else
  return detail::catalog(stop, {});
#endif
}

Result detail::install(const Package& package, [[maybe_unused]] const fs::path& versions, const std::stop_token& stop, [[maybe_unused]] const Report& report, [[maybe_unused]] const Fetch& request) {
  if (stop.stop_requested()) {
    return cancelled();
  }

  if (!valid(package)) {
    return failure(Error::InvalidPackage);
  }

#if ORE_NWJS_DOWNLOADS
  if (!versions.is_absolute() || versions.native().contains(fs::path::value_type{})) {
    return failure(Error::Storage);
  }

  const auto& system = SYSTEMS.at(static_cast<std::size_t>(package.platform));
  const auto arch = ARCHITECTURES.at(static_cast<std::size_t>(package.architecture));
  const auto version = "v" + package.version;
  const bool sdk = package.edition == Edition::SDK;
  const auto prefix = std::format("nwjs-{}{}-{}-{}", sdk ? "sdk-" : "", version, system.name, arch);
  const auto filename = prefix + std::string(system.suffix);
  const auto url = "https://dl.nwjs.io/" + version + "/";
  std::error_code error;
  fs::create_directories(versions, error);
  if (error || !regularDirectory(versions)) {
    return failure(Error::Storage);
  }

  auto base = versions;
  for (const auto& part : {version, std::string(system.name), std::string(arch)}) {
    base /= part;
    fs::create_directory(base, error);
    if (error || !regularDirectory(base)) {
      return failure(Error::Storage);
    }
  }

  const auto target = base / (sdk ? "sdk" : "runtime");
  if (fs::exists(fs::symlink_status(target, error))) {
    return failure(Error::AlreadyInstalled);
  }

  std::string manifest;
  auto status = readText(url + "SHASUMS256.txt", request, stop, manifest);
  if (stop.stop_requested() || status != Error::None) {
    return stop.stop_requested() ? cancelled() : failure(status);
  }

  const auto expected = checksum(manifest, filename);
  if (!expected) {
    return failure(Error::Checksum);
  }

  Workspace workspace;
  if (!workspace.create(base)) {
    return failure(Error::Storage);
  }

  const auto file = workspace.root / filename;
  const auto folder = workspace.root / "unpacked";
  status = downloadFile(url + filename, file, request, stop, report);
  if (!stop.stop_requested() && status == Error::None) {
    status = verify(file, *expected, stop, report);
  }

  if (!stop.stop_requested() && status == Error::None) {
    status = unpack(file, folder, prefix, system.program, stop, report);
  }

  if (stop.stop_requested() || status != Error::None) {
    return stop.stop_requested() ? cancelled() : failure(status);
  }

  if (!publish(folder, target)) {
    return failure(fs::exists(fs::symlink_status(target, error)) ? Error::AlreadyInstalled : Error::Storage);
  }

  return {.phase = Phase::Installed, .error = {}};
#else
  return failure(Error::Unavailable);
#endif
}

Result install(const Package& package, const fs::path& versions, const std::stop_token& stop, const Report& report) {
#if ORE_NWJS_DOWNLOADS
  return detail::install(package, versions, stop, report, fetch);
#else
  return detail::install(package, versions, stop, report, {});
#endif
}
} // namespace editor::download
