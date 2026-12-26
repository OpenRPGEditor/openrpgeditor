#include "Editor/Project/FilenameNormalizer.hpp"

#include <algorithm>
#include <filesystem>
#include <iterator>
#include <string>
#include <string_view>
#include <system_error>

#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <limits>
#include <windows.h>
#elifdef __linux__
#include <fcntl.h>
#endif

#if defined(__linux__) || defined(__APPLE__)
// renameat2 and renamex_np are OS extensions declared by the platform C header.
#include <stdio.h> // NOLINT(modernize-deprecated-headers)
#endif

namespace editor {
namespace {
namespace fs = std::filesystem;

bool sameAscii(std::string_view left, std::string_view right) {
  const auto fold = [](char letter) {
    return letter >= 'A' && letter <= 'Z' ? static_cast<char>(letter + ('a' - 'A')) : letter;
  };

  return std::ranges::equal(left, right, {}, fold, fold);
}

#ifdef _WIN32
fs::path entryName(const fs::path& parent, const fs::path& name, bool directory) {
  const auto file = parent / name;
  const auto handle = CreateFileW(file.c_str(), FILE_READ_ATTRIBUTES, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr, OPEN_EXISTING,
                                  FILE_FLAG_BACKUP_SEMANTICS | FILE_FLAG_OPEN_REPARSE_POINT, nullptr);
  if (handle == INVALID_HANDLE_VALUE) {
    return {};
  }

  BY_HANDLE_FILE_INFORMATION info{};
  std::wstring resolved;
  if (GetFileType(handle) == FILE_TYPE_DISK && GetFileInformationByHandle(handle, &info) && !(info.dwFileAttributes & FILE_ATTRIBUTE_REPARSE_POINT) &&
      directory == ((info.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) != 0)) {
    // A lexical path can retain the caller's case or a DOS alias. Ask the filesystem for the name of the opened entry.
    constexpr DWORD flags = FILE_NAME_NORMALIZED | VOLUME_NAME_NONE;
    const auto size = GetFinalPathNameByHandleW(handle, nullptr, 0, flags);
    if (size > 0) {
      resolved.resize(size);
      const auto length = GetFinalPathNameByHandleW(handle, resolved.data(), size, flags);
      resolved.resize(length < size ? length : 0);
    }
  }

  CloseHandle(handle);
  if (resolved.empty()) {
    return {};
  }

  // Wine and some network providers can retain the requested casing even
  // for normalized handles. The directory record carries the stored spelling.
  WIN32_FIND_DATAW entry{};
  const auto search = FindFirstFileW((parent / fs::path(resolved).filename()).c_str(), &entry);
  if (search == INVALID_HANDLE_VALUE) {
    return {};
  }

  FindClose(search);
  return (entry.dwFileAttributes & FILE_ATTRIBUTE_REPARSE_POINT) ? fs::path{} : fs::path(entry.cFileName);
}
#else
fs::path entryName(const fs::path& parent, const fs::path& name, bool directory) {
  std::error_code error;
  const auto expected = directory ? fs::file_type::directory : fs::file_type::regular;
  const auto status = fs::symlink_status(parent / name, error);
  if (status.type() != fs::file_type::not_found) {
    return !error && status.type() == expected ? name : fs::path{};
  }

  // A Windows-authored reference may have different casing. Never choose
  // between multiple entries on a case-sensitive filesystem.
  fs::path match;
  for (fs::directory_iterator it(parent, error), end; !error && it != end; it.increment(error)) {
    const auto candidate = it->path().filename();
    if (!sameAscii(candidate.native(), name.native())) {
      continue;
    }

    if (!match.empty() || it->symlink_status(error).type() != expected || error) {
      return {};
    }

    match = candidate;
  }

  return error ? fs::path{} : match;
}
#endif
} // namespace

std::filesystem::path FilenameNormalizer::path(std::string_view utf8) {
#ifdef _WIN32
  if (utf8.empty() || utf8.size() > static_cast<std::size_t>(std::numeric_limits<int>::max())) {
    return {};
  }

  std::wstring buffer(utf8.size(), L'\0');
  const int size = static_cast<int>(utf8.size());
  const int count = MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, utf8.data(), size, buffer.data(), size);
  if (count <= 0) {
    return {};
  }

  buffer.resize(static_cast<std::size_t>(count));
  return fs::path(buffer);
#else
  return {utf8};
#endif
}

std::string FilenameNormalizer::text(const fs::path& file) {
  const auto bytes = file.generic_u8string();
  return {bytes.begin(), bytes.end()};
}

fs::path FilenameNormalizer::resolve(const fs::path& root, std::string_view reference, Kind kind) {
  if (root.empty() || reference.empty() || reference.contains('\0') || reference.find_first_of(":*?") != std::string_view::npos) {
    return {};
  }

  std::string key(reference);
  std::ranges::replace(key, '\\', '/');
  if (key.starts_with('/') || key.ends_with('/') || key.ends_with("/.")) {
    return {};
  }

  const auto relative = path(key);
  fs::path result;
  for (auto it = relative.begin(); it != relative.end(); ++it) {
    if (*it == ".") {
      continue;
    }

    const auto& part = it->native();
    if (part.empty() || *it == ".." || part.back() == '.' || part.back() == ' ') {
      return {};
    }

    const auto actual = entryName(root / result, *it, kind == Kind::Directory || std::next(it) != relative.end());
    if (actual.empty()) {
      return {};
    }

    result /= actual;
  }

  return result;
}

fs::path FilenameNormalizer::asset(const fs::path& root, std::string_view reference, std::string_view extension) {
  if (reference.empty() || reference.ends_with('/') || reference.ends_with('\\')) {
    return {};
  }

  const auto leaf = reference.substr(reference.find_last_of("/\\") + 1);
  if (leaf == "." || leaf == "..") {
    return {};
  }

  // MV and MZ append the suffix before looking up a database stem. A space
  // or period at the end of the stem is internal to the resulting filename.
  auto asset = resolve(root, std::string(reference).append(extension));
  if (!asset.empty() || extension.empty() || !sameAscii(text(path(reference).extension()), extension)) {
    return asset;
  }

  // Resource pickers can also supply a complete filename.
  return resolve(root, reference);
}

bool FilenameNormalizer::renameCase(const fs::path& root, std::string_view from, std::string_view to) {
  if (from == to || !sameAscii(from, to)) {
    return false;
  }

  const auto source = resolve(root, from);
  const auto destination = path(to);
  if (source.empty() || text(source) != from || source.parent_path() != destination.parent_path()) {
    return false;
  }

  const auto before = root / source;
  const auto after = root / destination;
  // No replacement. In particular, a case-sensitive directory can already
  // contain both spellings, including two links to the same object.
#ifdef _WIN32
  const auto existing = resolve(root, to);
  if (!existing.empty() && existing != source) {
    return false;
  }

  if (MoveFileExW(before.c_str(), after.c_str(), MOVEFILE_WRITE_THROUGH) && resolve(root, to) == destination) {
    return true;
  }

  // Some Windows filesystems treat a case-only move as a no-op. Use a
  // recoverable sibling and never replace either an asset or a backup.
  auto backup = before;
  backup += L".ore-case.bak";
  if (resolve(root, from) != source || !MoveFileExW(before.c_str(), backup.c_str(), MOVEFILE_WRITE_THROUGH)) {
    return false;
  }

  if (!MoveFileExW(backup.c_str(), after.c_str(), MOVEFILE_WRITE_THROUGH)) {
    MoveFileExW(backup.c_str(), before.c_str(), MOVEFILE_WRITE_THROUGH);
    return false;
  }
#elifdef __linux__
  if (renameat2(AT_FDCWD, before.c_str(), AT_FDCWD, after.c_str(), RENAME_NOREPLACE) != 0) {
    return false;
  }
#elifdef __APPLE__
  if (renamex_np(before.c_str(), after.c_str(), RENAME_EXCL) != 0) {
    return false;
  }
#else
  return false;
#endif

  return resolve(root, to) == destination;
}
} // namespace editor
