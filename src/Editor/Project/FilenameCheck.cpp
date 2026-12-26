#include "Editor/Project/FilenameCheck.hpp"

#include "Database/DatabaseDocuments.hpp"
#include "Database/DatabaseFiles.hpp"
#include "Database/JsonTransaction.hpp"
#include "Editor/App/TranslationKey.hpp"
#include "Editor/Project/FilenameNormalizer.hpp"
#include "Editor/Project/ProjectReferences.hpp"
#include "Utils/AtomicFile.hpp"
#include <algorithm>
#include <atomic>
#include <cstddef>
#include <filesystem>
#include <functional>
#include <map>
#include <memory>
#include <nlohmann/json.hpp>
#include <set>
#include <stop_token>
#include <string>
#include <string_view>
#include <system_error>
#include <thread>
#include <tuple>
#include <utility>
#include <vector>

namespace editor {
namespace {
namespace fs = std::filesystem;
using Documents = rpgm::DatabaseDocuments;
using Reference = ProjectReferences::Reference;
using Json = nlohmann::ordered_json;

struct Match {
  std::string name;
  bool portable{};
};

Match resolve(const fs::path& root, const Reference& ref, bool mz) {
  auto extension = ref.extension;
  auto asset = FilenameNormalizer::asset(root, ref.directory + "/" + ref.name, extension);
  if (asset.empty() && ((!mz && extension == ".ogg") || extension == ".webm")) {
    extension = extension == ".ogg" ? ".m4a" : ".mp4";
    asset = FilenameNormalizer::asset(root, ref.directory + "/" + ref.name, extension);
  }

  if (asset.empty() && (ref.extension == ".png" || ref.extension == ".ogg")) {
    if (mz) {
      extension = ref.extension + "_";
    } else {
      extension = ref.extension == ".png" ? ".rpgmvp" : ".rpgmvo";
    }

    asset = FilenameNormalizer::asset(root, ref.directory + "/" + ref.name, extension);
    if (asset.empty() && !mz && ref.extension == ".ogg") {
      extension = ".rpgmvm";
      asset = FilenameNormalizer::asset(root, ref.directory + "/" + ref.name, extension);
    }
  }

  if (asset.empty()) {
    return {};
  }

  const auto actual = FilenameNormalizer::text(asset);
  if (!actual.starts_with(ref.directory + "/")) {
    return {actual, false};
  }

  // The engine appends the extension itself. Preserve dotted stems.
  const auto offset = ref.directory.size() + 1;
  return {actual.substr(offset, actual.size() - offset - extension.size()), true};
}

struct Finding {
  FilenameCheck::Issue issue;
  Reference ref;
  Documents::Input input;
};

using Extensions = std::set<std::string, std::less<>>;

Extensions engineExtensions(bool mz) {
  Extensions types{".css", ".html", ".js", ".json", ".mp4", ".ogg", ".otf", ".png", ".ttf", ".txt", ".webm", ".woff", ".woff2"};
  if (mz) {
    types.insert({".efkefc", ".efkmodel", ".ogg_", ".png_", ".rmmzsave", ".wasm"});
  } else {
    types.insert({".m4a", ".rpgmvm", ".rpgmvo", ".rpgmvp", ".rpgsave"});
  }

  return types;
}

std::string lower(std::string suffix) {
  for (auto& c : suffix) {
    if (c >= 'A' && c <= 'Z') {
      c = static_cast<char>(c + ('a' - 'A'));
    }
  }

  return suffix;
}

void scanExtensions(const fs::path& root, const Extensions& formats, std::vector<Finding>& results, std::stop_token stop) {
  std::set<std::string> reported;
  for (const auto& result : results) {
    if (result.issue.rename) {
      reported.insert(result.issue.current);
    }
  }

  std::error_code error;
  for (fs::recursive_directory_iterator it(root, fs::directory_options::skip_permission_denied, error), end; !error && it != end; it.increment(error)) {
    if (stop.stop_requested()) {
      return;
    }

    const auto& file = it->path();
    std::error_code statusError;
    const auto type = it->symlink_status(statusError).type();
    if (statusError || type == fs::file_type::symlink) {
      it.disable_recursion_pending();
      continue;
    }

    if (type == fs::file_type::directory) {
      const auto name = FilenameNormalizer::text(file.filename());
      if (name.starts_with('.') || name == "node_modules" || name == "oreconfig" || name == "editor" ||
          FilenameNormalizer::resolve(root, FilenameNormalizer::text(file.lexically_relative(root)), FilenameNormalizer::Kind::Directory).empty()) {
        it.disable_recursion_pending();
      }

      continue;
    }

    if (type != fs::file_type::regular || !file.has_extension()) {
      continue;
    }

    const auto suffix = FilenameNormalizer::text(file.extension());
    const auto expected = lower(suffix);
    if (suffix == expected || !formats.contains(expected)) {
      continue;
    }

    auto relative = file.lexically_relative(root);
    const auto current = FilenameNormalizer::text(relative);
    if (reported.contains(current)) {
      continue;
    }

    relative.replace_extension(expected);
    const auto target = FilenameNormalizer::text(relative);
    const auto existing = FilenameNormalizer::resolve(root, target);
    const bool collision = !existing.empty() && FilenameNormalizer::text(existing) != current;
    results.push_back({{FilenameNormalizer::text(file.filename()), FilenameNormalizer::text(relative.parent_path()), current, target,
                        collision ? trNoop("Name already in use") : trNoop("Extension case"), !collision, true},
                       {},
                       {}});
  }

  if (error) {
    results.push_back({{"", {}, {}, {}, trNoop("Incomplete folder scan")}, {}, {}});
  }
}

using Cache = std::map<std::tuple<std::string, std::string, std::string>, Match>;

void scanFile(const Documents& documents, std::string_view name, bool mz, bool sideView, Cache& cache, std::vector<Finding>& found, std::stop_token stop) {
  const auto root = documents.directory().parent_path();
  const auto expected = rpgm::files::projectRelative(name);
  const auto actual = FilenameNormalizer::resolve(root, expected);
  if (actual.empty()) {
    found.push_back({{std::string(name), {}, {}, expected, trNoop("Missing database file")}, {}, {}});
    return;
  }

  if (actual != fs::path(expected)) {
    const bool local = actual.parent_path() == fs::path(expected).parent_path();
    found.push_back({{std::string(name), {}, FilenameNormalizer::text(actual), expected, trNoop("Database filename"), local, true}, {}, {}});
  }

  const auto file = root / expected;
  auto input = documents.find(file);
  if (!input) {
    input = Documents::read(root / actual);
  }

  if (!input) {
    found.push_back({{std::string(name), {}, {}, {}, trNoop("Cannot read database file")}, {}, {}});
    return;
  }

  ProjectReferences::visit(name, input->value(), mz, sideView, [&](const Reference& ref) {
    if (stop.stop_requested()) {
      return;
    }

    const auto [it, fresh] = cache.try_emplace(std::tuple{ref.directory, ref.name, ref.extension});
    if (fresh) {
      it->second = resolve(root, ref, mz);
    }

    const auto& match = it->second;
    if (match.portable && match.name == ref.name) {
      return;
    }

    const bool missing = match.name.empty();
    const char* message = trNoop("Folder case mismatch");
    if (missing) {
      message = trNoop("Missing or ambiguous");
    } else if (match.portable) {
      message = trNoop("Reference differs from disk");
    }
    found.push_back({{std::string(name), ref.pointer, ref.name, match.name, message, missing || match.portable}, ref, input});
  });
}
} // namespace

struct FilenameCheck::Impl {
  std::shared_ptr<Documents> documents;
  Extensions builtins;
  Extensions custom;
  Extensions automatic;
  std::vector<PluginExtensions::Candidate> editor;
  std::vector<PluginExtensions::Candidate> discovered;
  std::vector<PluginExtensions::Candidate> candidates;
  bool scanningPlugins{};
  bool mz{};
  bool changed{};
  std::vector<int> ids;
  std::vector<Issue> issues;
  std::string status;
  std::vector<Finding> found;
  std::atomic_bool finished{};
  std::jthread worker;
};

FilenameCheck::FilenameCheck()
: m_state(std::make_unique<Impl>()) {}

FilenameCheck::~FilenameCheck() = default;

void FilenameCheck::clear() {
  m_state = std::make_unique<Impl>();
}

void FilenameCheck::setProject(std::shared_ptr<Documents> documents, bool mz, std::vector<int> ids) {
  clear();
  m_state->documents = std::move(documents);
  m_state->mz = mz;
  m_state->builtins = engineExtensions(mz);
  m_state->ids = std::move(ids);
}

const std::vector<FilenameCheck::Issue>& FilenameCheck::issues() const {
  return m_state->issues;
}

std::string_view FilenameCheck::status() const {
  return m_state->status;
}

bool FilenameCheck::busy() const {
  return m_state->worker.joinable();
}

bool FilenameCheck::changed() const {
  return m_state->changed;
}

void FilenameCheck::rescan() {
  if (busy() || !m_state->documents) {
    return;
  }

  m_state->issues.clear();
  m_state->found.clear();
  m_state->status = trNoop("Checking filenames…");
  m_state->finished = false;
  // Copy the index of immutable inputs on the UI thread. The worker never
  // touches the live database or publishes partially scanned documents.
  m_state->worker = std::jthread([state = m_state.get(), documents = *m_state->documents](std::stop_token stop) {
    Cache cache;
    auto formats = state->builtins;
    formats.insert(state->custom.begin(), state->custom.end());
    formats.insert(state->automatic.begin(), state->automatic.end());
    const auto system = documents.find(documents.directory() / rpgm::files::SYSTEM);
    const bool sideView = system && system->value().contains("optSideView") && system->value().at("optSideView") == true;
    for (const auto file : rpgm::files::CORE) {
      if (stop.stop_requested()) {
        return;
      }

      scanFile(documents, file, state->mz, sideView, cache, state->found, stop);
    }

    for (int id : state->ids) {
      if (stop.stop_requested()) {
        return;
      }

      if (id > 0) {
        scanFile(documents, rpgm::files::mapName(id), state->mz, sideView, cache, state->found, stop);
      }
    }

    scanExtensions(documents.directory().parent_path(), formats, state->found, stop);
    state->finished = true;
  });
}

bool FilenameCheck::update() {
  if (!busy() || !m_state->finished) {
    return false;
  }

  m_state->worker.join();
  if (m_state->scanningPlugins) {
    m_state->scanningPlugins = false;
    m_state->candidates = m_state->editor;
    m_state->candidates.insert(m_state->candidates.end(), m_state->discovered.begin(), m_state->discovered.end());
    m_state->status = m_state->discovered.empty() ? trNoop("No additional engine formats found.") : trNoop("Select an extension to register it.");
    return true;
  }
  for (const auto& finding : m_state->found) {
    m_state->issues.push_back(finding.issue);
  }

  m_state->status = m_state->issues.empty() ? trNoop("No filename issues found.") : trNoop("Review the references before applying changes.");
  return true;
}

const std::vector<PluginExtensions::Candidate>& FilenameCheck::candidates() const {
  return m_state->candidates;
}

bool FilenameCheck::registered(std::string_view extension) const {
  return m_state->builtins.contains(extension) || m_state->automatic.contains(extension) || m_state->custom.contains(extension);
}

bool FilenameCheck::canRegister(std::string_view extension) const {
  return !m_state->builtins.contains(extension) && !m_state->automatic.contains(extension) && std::ranges::any_of(m_state->candidates, [&](const auto& entry) {
    return entry.extension == extension;
  });
}

void FilenameCheck::setRegistered(std::string_view extension, bool enabled) {
  if (busy() || !canRegister(extension)) {
    return;
  }

  if (enabled) {
    m_state->custom.emplace(extension);
  } else {
    m_state->custom.erase(std::string(extension));
  }
}

void FilenameCheck::addEditorExtension(std::string_view plugin, std::string_view extension) {
  if (busy() || !m_state->documents || plugin.empty() || !extension.starts_with('.') || extension.size() < 2 || extension.size() > 17 ||
      extension.substr(1).find_first_not_of("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789") != std::string_view::npos) {
    return;
  }

  const auto suffix = lower(std::string(extension));
  if (m_state->automatic.insert(suffix).second) {
    m_state->editor.push_back({std::string(plugin), suffix});
    m_state->candidates = m_state->editor;
  }
}

void FilenameCheck::scanPlugins() {
  if (busy() || !m_state->documents) {
    return;
  }

  m_state->status = trNoop("Scanning enabled engine plugins…");
  m_state->finished = false;
  m_state->scanningPlugins = true;
  m_state->worker = std::jthread([state = m_state.get(), root = m_state->documents->directory().parent_path()] {
    state->discovered = PluginExtensions::scan(root);
    state->finished = true;
  });
}

bool FilenameCheck::apply(std::size_t row, std::string_view replacement) {
  if (busy() || row >= m_state->issues.size() || !m_state->issues.at(row).editable || replacement.empty()) {
    return false;
  }

  const auto& finding = m_state->found.at(row);
  if (finding.issue.rename) {
    const auto root = m_state->documents->directory().parent_path();
    if (replacement != finding.issue.suggested || !FilenameNormalizer::renameCase(root, finding.issue.current, replacement)) {
      m_state->status = trNoop("Cannot rename this file. Check the folder and destination.");
      return false;
    }

    m_state->changed = true;
    m_state->found.erase(m_state->found.begin() + static_cast<std::ptrdiff_t>(row));
    m_state->issues.erase(m_state->issues.begin() + static_cast<std::ptrdiff_t>(row));
    m_state->status = trNoop("File renamed.");
    return true;
  }

  return applyReferences(row, replacement, false);
}

bool FilenameCheck::applySuggestedReferences(std::size_t row) {
  if (busy() || row >= m_state->issues.size()) {
    return false;
  }

  const auto& issue = m_state->issues.at(row);
  if (!issue.editable || issue.rename || issue.suggested.empty()) {
    return false;
  }

  return applyReferences(row, {}, true);
}

bool FilenameCheck::applyReferences(std::size_t row, std::string_view replacement, bool batch) {
  const auto& finding = m_state->found.at(row);
  const auto root = m_state->documents->directory().parent_path();
  const auto expected = rpgm::files::projectRelative(finding.issue.file);
  if (FilenameNormalizer::resolve(root, expected) != fs::path(expected)) {
    m_state->status = trNoop("The database path changed. Reopen the project.");
    return false;
  }

  auto data = finding.input->value();
  // Validate every destination against the scan before staging any bytes.
  // Leave unresolved rows available for manual editing after publication.
  const auto name = finding.issue.file;
  std::set<std::string> edited;
  Cache cache;
  for (const auto& candidate : m_state->found) {
    const auto& issue = candidate.issue;
    if (issue.file != name || issue.rename || !issue.editable || (batch ? issue.suggested.empty() : &candidate != &finding)) {
      continue;
    }

    auto ref = candidate.ref;
    ref.name = batch ? std::string_view(issue.suggested) : replacement;
    const auto [entry, fresh] = cache.try_emplace(std::tuple{ref.directory, ref.name, ref.extension});
    if (fresh) {
      entry->second = resolve(root, ref, m_state->mz);
    }

    const auto& match = entry->second;
    if (!match.portable || match.name.empty() || match.name == candidate.ref.name || (batch && match.name != issue.suggested)) {
      m_state->status = trNoop("Choose an existing asset with a different, unambiguous name.");
      return false;
    }

    const Json::json_pointer pointer(ref.pointer);
    if (!data.contains(pointer) || data.at(pointer) != candidate.ref.name) {
      m_state->status = trNoop("The reference has changed. Check the project again.");
      return false;
    }

    data.at(pointer) = match.name;
    edited.insert(ref.pointer);
  }

  const auto& original = finding.input->source();
  auto bytes = data.dump(original.contains("\n    ") ? 4 : -1, ' ', false, Json::error_handler_t::replace);
  const auto file = root / expected;
  rpgm::AtomicFile output(file);
  if (Json::parse(bytes, nullptr, false) != data || !output.stageChecked(bytes, original) || !output.commit()) {
    m_state->status = trNoop("Cannot save this reference. Check for external changes or write errors.");
    return false;
  }

  const auto updated = std::make_shared<rpgm::JsonTransaction>(std::move(data), std::move(bytes));
  m_state->documents->publish(file, updated);
  const auto applied = [&](const Issue& issue) {
    return issue.file == name && !issue.rename && edited.contains(issue.pointer);
  };

  for (auto& other : m_state->found) {
    if (other.issue.file == name && other.input) {
      other.input = updated;
    }
  }

  std::erase_if(m_state->found, [&](const Finding& other) {
    return applied(other.issue);
  });
  std::erase_if(m_state->issues, applied);
  m_state->changed = true;
  m_state->status = trNoop("Reference updated.");
  return true;
}
} // namespace editor
