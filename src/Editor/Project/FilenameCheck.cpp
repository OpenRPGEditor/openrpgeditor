#include "Editor/Project/FilenameCheck.hpp"
#include "Database/JsonFormat.hpp"

#include "Database/DatabaseDocuments.hpp"
#include "Database/DatabaseFiles.hpp"
#include "Database/JsonTransaction.hpp"
#include "Database/Plugins.hpp"
#include "Editor/App/TranslationKey.hpp"
#include "Editor/Project/FilenameNormalizer.hpp"
#include "Editor/Project/PluginExtensions.hpp"
#include "Editor/Project/ProjectReferences.hpp"
#include "Utils/AtomicFile.hpp"
#include <algorithm>
#include <atomic>
#include <cstddef>
#include <filesystem>
#include <fstream>
#include <functional>
#include <ios>
#include <map>
#include <memory>
#include <nlohmann/json.hpp>
#include <nlohmann/json_fwd.hpp>
#include <optional>
#include <set>
#include <span>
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
  // Engine fields are stems, even when the stem itself ends with the suffix.
  // Explicit names (MZ fonts) use an empty extension.
  const auto path = ref.directory + "/" + ref.name;
  auto extension = ref.extension;
  auto asset = FilenameNormalizer::resolve(root, path + extension);
  if (asset.empty() && ((!mz && extension == ".ogg") || extension == ".webm")) {
    extension = extension == ".ogg" ? ".m4a" : ".mp4";
    asset = FilenameNormalizer::resolve(root, path + extension);
  }

  if (asset.empty() && (ref.extension == ".png" || ref.extension == ".ogg")) {
    if (mz) {
      extension = ref.extension + "_";
    } else {
      extension = ref.extension == ".png" ? ".rpgmvp" : ".rpgmvo";
    }

    asset = FilenameNormalizer::resolve(root, path + extension);
    if (asset.empty() && !mz && ref.extension == ".ogg") {
      extension = ".rpgmvm";
      asset = FilenameNormalizer::resolve(root, path + extension);
    }
  }

  if (asset.empty()) {
    return {};
  }

  const auto actual = FilenameNormalizer::text(asset);
  if (!actual.starts_with(ref.directory + "/")) {
    return {.name = actual, .portable = false};
  }

  // The engine appends the extension itself. Preserve dotted stems.
  const auto offset = ref.directory.size() + 1;
  return {.name = actual.substr(offset, actual.size() - offset - extension.size()), .portable = true};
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
  for (auto& letter : suffix) {
    if (letter >= 'A' && letter <= 'Z') {
      letter = static_cast<char>(letter + ('a' - 'A'));
    }
  }

  return suffix;
}

void scanExtensions(const fs::path& root, const Extensions& formats, std::vector<Finding>& results, const std::stop_token& stop) {
  // MV loads font URLs verbatim from CSS. A case-only rename would break
  // the stylesheet, so keep these for manual review.
  const auto css = FilenameNormalizer::resolve(root, "fonts/gamefont.css");
  std::string stylesheet;
  bool readable = true;
  if (!css.empty()) {
    std::ifstream input(root / css, std::ios::binary | std::ios::ate);
    constexpr std::streamoff limit = 1'048'576;
    const auto size = input.tellg();
    readable = size >= 0 && size <= limit;
    if (readable) {
      stylesheet.resize(static_cast<std::size_t>(size));
      readable = input.seekg(0).read(stylesheet.data(), size) && input.peek() == std::char_traits<char>::eof() && !input.bad();
    }
  }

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
    const auto filename = FilenameNormalizer::text(file.filename());
    const bool linked = current.starts_with("fonts/") && (!readable || stylesheet.contains(filename));
    const char* message = trNoop("Extension case");
    if (collision) {
      message = trNoop("Name already in use");
    } else if (linked) {
      message = trNoop("Update gamefont.css and the font together.");
    }

    results.push_back({
        .issue =
            {
                .file = filename,
                .pointer = FilenameNormalizer::text(relative.parent_path()),
                .current = current,
                .suggested = target,
                .message = message,
                .editable = !collision && !linked,
                .rename = true,
            },
        .ref = {},
        .input = {},
    });
  }

  if (error) {
    results.push_back({
        .issue =
            {
                .file = "",
                .pointer = {},
                .current = {},
                .suggested = {},
                .message = trNoop("Incomplete folder scan"),
            },
        .ref = {},
        .input = {},
    });
  }
}

using Cache = std::map<std::tuple<std::string, std::string, std::string>, Match>;

void scanFile(const Documents& documents, std::string_view name, bool mz, bool sideView, Cache& cache, std::vector<Finding>& found, const std::stop_token& stop) {
  const auto root = documents.directory().parent_path();
  const auto expected = rpgm::files::projectRelative(name);
  const auto actual = FilenameNormalizer::resolve(root, expected);
  if (actual.empty()) {
    found.push_back({
        .issue =
            {
                .file = std::string(name),
                .pointer = {},
                .current = {},
                .suggested = expected,
                .message = trNoop("Missing database file"),
            },
        .ref = {},
        .input = {},
    });
    return;
  }

  if (actual != fs::path(expected)) {
    const bool local = actual.parent_path() == fs::path(expected).parent_path();
    found.push_back({
        .issue =
            {
                .file = std::string(name),
                .pointer = {},
                .current = FilenameNormalizer::text(actual),
                .suggested = expected,
                .message = trNoop("Database filename"),
                .editable = local,
                .rename = true,
            },
        .ref = {},
        .input = {},
    });
  }

  const auto file = root / expected;
  auto input = documents.find(file);
  if (!input) {
    input = Documents::read(root / actual);
  }

  if (!input) {
    found.push_back({
        .issue =
            {
                .file = std::string(name),
                .pointer = {},
                .current = {},
                .suggested = {},
                .message = trNoop("Cannot read database file"),
            },
        .ref = {},
        .input = {},
    });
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
    found.push_back({
        .issue =
            {
                .file = std::string(name),
                .pointer = ref.pointer,
                .current = ref.name,
                .suggested = match.name,
                .message = message,
                .editable = missing || match.portable,
            },
        .ref = ref,
        .input = input,
    });
  });
}

Documents::Input stageDocument(const std::filesystem::path& file, rpgm::AtomicFile& output, const Documents::Input& input, Json data) {
  const auto& original = input->source();
  auto bytes = data.dump(rpgm::jsonIndent(file), ' ', false, Json::error_handler_t::replace);
  if (Json::parse(bytes, nullptr, false) != data || !output.stageChecked(bytes, original)) {
    return {};
  }

  return std::make_shared<rpgm::JsonTransaction>(std::move(data), std::move(bytes));
}
} // namespace

struct FilenameCheck::Impl {
  std::shared_ptr<Documents> documents;
  std::optional<std::vector<Plugin>> plugins;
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
  std::atomic_bool finished;
  std::jthread worker;

  bool renameFont(const Issue& issue) {
    const auto root = documents->directory().parent_path();
    const auto expected = rpgm::files::projectRelative(rpgm::files::SYSTEM);
    if (FilenameNormalizer::resolve(root, expected) != fs::path(expected)) {
      return false;
    }

    const auto file = root / expected;
    const auto input = documents->open(file);
    if (!input) {
      return false;
    }

    auto data = input->value();
    std::set<std::string> fields;
    ProjectReferences::visit(rpgm::files::SYSTEM, data, true, false, [&](const Reference& ref) {
      if (ref.directory == "fonts" && FilenameNormalizer::text(FilenameNormalizer::resolve(root, "fonts/" + ref.name)) == issue.current) {
        fields.insert(ref.pointer);
      }
    });

    if (fields.empty()) {
      return FilenameNormalizer::renameCase(root, issue.current, issue.suggested);
    }

    for (const auto& pointer : fields) {
      data.at(Json::json_pointer(pointer)) = issue.suggested.substr(std::string_view("fonts/").size());
    }

    rpgm::AtomicFile output(file);
    const auto updated = stageDocument(file, output, input, std::move(data));
    if (!updated || !FilenameNormalizer::renameCase(root, issue.current, issue.suggested)) {
      return false;
    }

    if (!output.commit()) {
      if (!FilenameNormalizer::renameCase(root, issue.suggested, issue.current)) {
        changed = true;
        status = trNoop("Font rollback failed. Check System.json and the font filename.");
      }

      return false;
    }

    documents->publish(file, updated);
    for (auto& other : found) {
      if (other.issue.file == rpgm::files::SYSTEM && other.input) {
        other.input = updated;
      }
    }

    const auto replaced = [&](const Issue& other) {
      return other.file == rpgm::files::SYSTEM && fields.contains(other.pointer);
    };

    std::erase_if(found, [&](const Finding& other) {
      return replaced(other.issue);
    });
    std::erase_if(issues, replaced);
    return true;
  }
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

void FilenameCheck::setProject(std::shared_ptr<Documents> documents, bool mz, std::vector<int> ids, std::span<const Plugin> plugins) {
  setProject(std::move(documents), mz, std::move(ids));
  // The worker must never borrow live plugin records. An empty project list
  // is authoritative too. Only standalone scans read the deployment manifest.
  m_state->plugins.emplace(plugins.begin(), plugins.end());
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
  m_state->worker = std::jthread([state = m_state.get(), documents = *m_state->documents](const std::stop_token& stop) {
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

    for (const int id : state->ids) {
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
    m_state->editor.push_back({.plugin = std::string(plugin), .extension = suffix});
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
    state->discovered = state->plugins ? PluginExtensions::scan(root, *state->plugins) : PluginExtensions::scan(root);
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
    const auto issue = finding.issue;
    m_state->status = trNoop("Cannot rename this file. Check the folder and destination.");
    if (replacement != issue.suggested) {
      return false;
    }

    const bool font = m_state->mz && issue.current.starts_with("fonts/");
    if (!(font ? m_state->renameFont(issue) : FilenameNormalizer::renameCase(root, issue.current, issue.suggested))) {
      return false;
    }

    m_state->changed = true;
    const auto renamed = [&](const Issue& other) {
      return other.rename && other.current == issue.current;
    };
    std::erase_if(m_state->found, [&](const Finding& other) {
      return renamed(other.issue);
    });
    std::erase_if(m_state->issues, renamed);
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

  const auto file = root / expected;
  rpgm::AtomicFile output(file);
  const auto updated = stageDocument(file, output, finding.input, std::move(data));
  if (!updated || !output.commit()) {
    m_state->status = trNoop("Cannot save this reference. Check for external changes or write errors.");
    return false;
  }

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
