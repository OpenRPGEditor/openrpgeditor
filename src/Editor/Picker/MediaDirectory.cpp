#include "Editor/Picker/MediaDirectory.hpp"
#include "Editor/Project/ResourceManager.hpp"
#include <algorithm>
#include <array>
#include <cctype>
#include <map>

namespace editor {
namespace {
namespace fs = std::filesystem;

bool folder(const fs::path& path) {
  std::error_code ec;
  return fs::is_directory(fs::symlink_status(path, ec));
}

std::string joined(std::string_view prefix, std::string_view name) {
  return prefix.empty() ? std::string(name) : std::string(prefix) + "/" + std::string(name);
}

int priority(MediaDirectory::Type type, const fs::path& file) {
  auto extension = file.extension().string();
  std::ranges::transform(extension, extension.begin(), [](unsigned char c) {
    return char(std::tolower(c));
  });

  if (type == MediaDirectory::Type::Image) {
    return extension == ".png" ? 1 : 0;
  }

  constexpr std::array extensions{".flac", ".mp3", ".wav", ".m4a", ".ogg"};
  const auto it = std::ranges::find(extensions, extension);
  return it == extensions.end() ? 0 : int(it - extensions.begin() + 1);
}
} // namespace

bool MediaDirectory::directory(std::string_view prefix) const {
  if (m_root.empty() || m_category.empty() || !ResourceManager::validSheetName(m_category) || !ResourceManager::validSheetName(prefix) || !folder(m_root)) {
    return false;
  }

  auto path = m_root;
  for (const auto& part : fs::path(m_category) / prefix) {
    path /= part;
    if (!folder(path)) {
      return false;
    }
  }

  return true;
}

bool MediaDirectory::available(const fs::path& file) const {
  if (file.empty()) {
    return false;
  }

  const auto relative = file.lexically_relative(m_root / m_category);
  if (relative.empty() || !ResourceManager::validSheetName(relative.generic_string()) || !directory(relative.parent_path().generic_string())) {
    return false;
  }

  std::error_code ec;
  return fs::is_regular_file(fs::symlink_status(file, ec));
}

void MediaDirectory::open(const fs::path& root, std::string_view category, std::string_view selected, Type type) {
  // The configured media root may be a shared development asset folder.
  // Resolve it once, then reject links in every component below it.
  std::error_code ec;
  m_root = root.empty() ? fs::path{} : fs::canonical(root, ec);
  if (ec) {
    m_root.clear();
  }

  m_category = category;
  std::ranges::replace(m_category, '\\', '/');
  m_type = type;
  m_prefix.clear();
  if (ResourceManager::validSheetName(selected)) {
    std::string key(selected);
    std::ranges::replace(key, '\\', '/');
    // Walk only the leading directories. A stale leaf (or even a missing
    // subdirectory) should still open at its nearest existing ancestor.
    if (directory({})) {
      auto path = m_root / m_category;
      for (const auto& part : fs::path(key).parent_path()) {
        path /= part;
        if (!folder(path)) {
          break;
        }

        m_prefix = joined(m_prefix, part.generic_string());
      }
    }
  }

  scan();
}

void MediaDirectory::addFolder(glacier::ListWidget& list, std::string label) {
  if (m_icon.isNull()) {
    m_icon = ResourceManager::instance()->loadEditorTexture("icons/fontawesome/folder-open.svg", m_tint);
  }

  list.addItem(std::move(label), m_icon);
}

void MediaDirectory::tintFolders(glacier::ListWidget& list, glacier::Color color) {
  if (m_tint && m_tint->toABGR32() == color.toABGR32()) {
    return;
  }

  m_tint = color;
  if (m_icon.isNull()) {
    return;
  }

  m_icon = ResourceManager::instance()->loadEditorTexture("icons/fontawesome/folder-open.svg", color);
  for (int i = 0; i < list.count(); ++i) {
    if (!list.cellIcon(i, 0).isNull()) {
      list.setCellIcon(i, 0, m_icon);
    }
  }
}

bool MediaDirectory::enter(std::string_view label) {
  if (label.empty()) {
    return false;
  }

  auto target = m_prefix;
  if (label == "..") {
    if (m_prefix.empty()) {
      return false;
    }

    target = fs::path(m_prefix).parent_path().generic_string();
  } else {
    if (!std::ranges::any_of(m_entries, [label](const Entry& e) {
          return e.folder && e.label == label;
        })) {
      return false;
    }

    target = joined(m_prefix, label);
  }

  if (!directory(target)) {
    return false;
  }

  m_prefix = std::move(target);
  scan();
  return true;
}

void MediaDirectory::scan() {
  m_entries.clear();
  if (!m_prefix.empty()) {
    m_entries.push_back({"..", {}, {}, true});
  }

  if (!directory(m_prefix)) {
    return;
  }

  const auto path = m_root / m_category / m_prefix;
  std::vector<std::string> folders;
  std::map<std::string, fs::path> files;
  std::error_code ec;
  for (fs::directory_iterator it(path, ec); !ec && it != fs::directory_iterator{}; it.increment(ec)) {
    std::error_code error;
    const auto status = it->symlink_status(error);
    const auto name = it->path().filename().generic_string();
    if (error || !ResourceManager::validSheetName(name) || name.contains('\\')) {
      continue;
    }

    if (fs::is_directory(status)) {
      folders.push_back(name);
      continue;
    }

    if (!fs::is_regular_file(status)) {
      continue;
    }

    const int rank = priority(m_type, it->path());
    if (!rank) {
      continue;
    }

    const auto stem = it->path().stem().generic_string();
    if (!ResourceManager::validSheetName(stem)) {
      continue;
    }

    auto& file = files[stem];
    if (file.empty() || priority(m_type, file) < rank) {
      file = it->path();
    }
  }

  std::ranges::sort(folders);
  for (auto& name : folders) {
    m_entries.push_back({std::move(name), {}, {}, true});
  }

  for (auto& [stem, file] : files) {
    m_entries.push_back({stem, joined(m_prefix, stem), std::move(file)});
  }
}
} // namespace editor
