#include "Database/PackageManifest.hpp"

#include "Database/ProjectFiles.hpp"

#include <chrono>
#include <fstream>
#include <limits>

namespace ProjectFiles {
namespace {
namespace fs = std::filesystem;
using Json = nlohmann::ordered_json;

bool readPackage(const fs::path& path, std::optional<std::string>& contents) {
  std::error_code ec;
  const auto status = fs::symlink_status(path, ec);
  if (status.type() == fs::file_type::not_found) {
    contents.reset();
    return true;
  }
  if (ec || !fs::is_regular_file(status))
    return false;
  std::ifstream input(path, std::ios::binary);
  if (!input)
    return false;
  auto& bytes = contents.emplace();
  char chunk[8192];
  do {
    input.read(chunk, sizeof(chunk));
    bytes.append(chunk, static_cast<size_t>(input.gcount()));
  } while (input);
  return input.eof() && !input.bad();
}

bool hasText(const Json& field) { return field.is_string() && field.get_ref<const std::string&>().find_first_not_of(" \r\n\t") != std::string::npos; }

bool checkOptions(const Json& object, const std::string& prefix, std::initializer_list<const char*> strings, std::initializer_list<const char*> flags, std::string& error) {
  for (auto key : strings) {
    if (object.contains(key) && !object[key].is_string()) {
      error = prefix + key + " must be a string.";
      return false;
    }
  }
  for (auto key : flags) {
    if (object.contains(key) && !object[key].is_boolean()) {
      error = prefix + key + " must be true or false.";
      return false;
    }
  }
  return true;
}
} // namespace

bool PackageManifest::open(const fs::path& packageFile) {
  *this = PackageManifest{};
  std::error_code ec;
  const auto path = fs::absolute(packageFile, ec);
  std::optional<std::string> bytes;
  if (ec || !readPackage(path, bytes)) {
    m_error = "Could not read package.json.";
    return false;
  }
  if (bytes) {
    auto parsed = Json::parse(*bytes, nullptr, false);
    if (!parsed.is_object()) {
      m_path = path;
      m_original = std::move(bytes);
      m_malformed = true;
      m_error = "package.json must contain a valid JSON object.";
      return false;
    }
    m_document = std::move(parsed);
  }
  m_original = std::move(bytes);
  m_path = path;
  return true;
}

bool PackageManifest::regenerate(std::string_view title, bool mz, int width, int height) {
  if (m_path.empty() || (exists() && !m_malformed)) {
    m_error = "Regeneration requires a missing or malformed package.";
    return false;
  }
  Json defaults = {{"name", packageNameFromTitle(title)}, {"main", "index.html"}};
  if (mz)
    defaults["chromium-args"] = "--force-color-profile=srgb";
  else
    defaults["js-flags"] = "--expose-gc";
  auto& window = defaults["window"];
  window["title"] = title;
  window["width"] = width;
  window["height"] = height;
  window["icon"] = "icon/icon.png";
  if (mz)
    window["position"] = "center";
  else
    window["toolbar"] = false;
  if (!validate(defaults))
    return false;
  if (m_malformed) {
    auto backup = m_path;
    backup += ".bak";
    std::ofstream output(backup, std::ios::binary | std::ios::noreplace);
    output << *m_original;
    output.close();
    if (!output) {
      m_error = "Could not create package.json.bak. Check for an existing backup.";
      return false;
    }
  }
  const bool previous = m_malformed;
  m_malformed = false;
  if (save(defaults))
    return true;
  m_malformed = previous;
  return false;
}

bool PackageManifest::validate(const Json& candidate) {
  m_error.clear();
  if (!candidate.is_object()) {
    m_error = "The package must be a JSON object.";
    return false;
  }
  if (!candidate.contains("name") || !candidate["name"].is_string()) {
    m_error = "Enter a package name.";
    return false;
  }
  // RPG Maker MV ships projects with an empty name. Keep it until the user changes it.
  const auto& name = candidate["name"].get_ref<const std::string&>();
  const bool unchangedEmpty = name.empty() && m_document.contains("name") && m_document["name"] == "";
  if (!unchangedEmpty && !isValidPackageName(name)) {
    m_error = "Use a lowercase, URL-safe package name of up to 214 characters that does not start with a dot or underscore.";
    return false;
  }
  if (!candidate.contains("main") || !hasText(candidate["main"])) {
    m_error = "Enter the main file or URL.";
    return false;
  }
  if (!checkOptions(candidate, "", {"version", "description", "js-flags", "chromium-args"}, {"nodejs"}, m_error))
    return false;
  if (!candidate.contains("window"))
    return true;

  const auto& window = candidate["window"];
  if (!window.is_object()) {
    m_error = "window must be an object.";
    return false;
  }
  if (!checkOptions(window, "window.", {"title", "icon", "position"}, {"toolbar", "frame", "resizable", "fullscreen", "always_on_top"}, m_error))
    return false;
  for (const auto key : {"width", "height", "min_width", "min_height", "max_width", "max_height"}) {
    const auto field = window.find(key);
    if (field != window.end() && (!field->is_number_integer() || *field < 1 || *field > std::numeric_limits<int>::max())) {
      m_error = std::string("window.") + key + " must be a positive whole number.";
      return false;
    }
  }
  return true;
}

bool PackageManifest::save(const Json& candidate) {
  if (m_path.empty() || m_malformed) {
    m_error = "Open a package before saving.";
    return false;
  }
  if (!validate(candidate))
    return false;

  auto bytes = candidate.dump(4, ' ', false, Json::error_handler_t::replace) + '\n';
  if (Json::parse(bytes, nullptr, false) != candidate) {
    m_error = "The package contains data that cannot be stored as JSON.";
    return false;
  }

  // Keep the staging file on the same filesystem as the destination.
  auto temporary = m_path;
  temporary += ".tmp-" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count());
  std::ofstream output(temporary, std::ios::binary | std::ios::noreplace);
  if (!output) {
    m_error = "Could not create a temporary package file.";
    return false;
  }
  output << bytes;
  output.close();

  std::error_code ec;
  std::optional<std::string> current;
  if (!output)
    m_error = "Could not write the temporary package file.";
  else if (!readPackage(m_path, current))
    m_error = "Could not check package.json for changes.";
  else if (current != m_original)
    m_error = "package.json changed on disk. Reopen it before saving.";
  else if (m_original) {
    const auto permissions = fs::status(m_path, ec).permissions();
    if (!ec)
      fs::permissions(temporary, permissions, ec);
    if (!ec)
      fs::rename(temporary, m_path, ec);
  } else {
    // A new package must never replace a file that appeared since the check.
    fs::create_hard_link(temporary, m_path, ec);
  }
  if (ec)
    m_error = "Could not install package.json. Check the project directory permissions.";
  if (!m_original || !m_error.empty())
    fs::remove(temporary, ec);
  if (!m_error.empty())
    return false;
  m_original = std::move(bytes);
  m_document = candidate;
  return true;
}

} // namespace ProjectFiles
