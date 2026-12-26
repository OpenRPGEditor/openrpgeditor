#include "Editor/Project/ResourceManager.hpp"
#include "Editor/Graphics/HueRotation.hpp"
#include "Editor/Project/FilenameNormalizer.hpp"
#include <algorithm>
#include <filesystem>
#include <format>
#include <list>
#include <mutex>
#include <system_error>
#include <unordered_map>
#include <variant>

#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#else
#include <sys/stat.h>
#endif

using glacier::Image;
namespace fs = std::filesystem;

namespace {
fs::path assetPath(const fs::path& root, std::string_view name, std::string_view extension) {
  const auto relative = editor::FilenameNormalizer::asset(root, name, extension);
  return relative.empty() ? fs::path{} : root / relative;
}

struct FileKey {
  std::string id;
  std::uint64_t size{};
};

// Use file identity instead of the spelling of its path. Include version
// metadata so replacing an asset cannot reuse the previous decoded contents.
std::optional<FileKey> identify(fs::path& path) {
#ifdef _WIN32
  path.make_preferred();
  const auto handle = CreateFileW(path.c_str(), FILE_READ_ATTRIBUTES, FILE_SHARE_DELETE | FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
  if (handle == INVALID_HANDLE_VALUE) {
    return {};
  }

  BY_HANDLE_FILE_INFORMATION info{};
  const bool valid = GetFileType(handle) == FILE_TYPE_DISK && GetFileInformationByHandle(handle, &info) && !(info.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY);
  CloseHandle(handle);
  if (!valid) {
    return {};
  }

  const auto size = (std::uint64_t(info.nFileSizeHigh) << 32) | info.nFileSizeLow;
  return FileKey{std::format("{}:{}:{}:{}:{}:{}", info.dwVolumeSerialNumber, info.nFileIndexHigh, info.nFileIndexLow, info.ftLastWriteTime.dwHighDateTime, info.ftLastWriteTime.dwLowDateTime, size),
                 size};
#else
  if (path.native().contains('\\')) {
    auto name = path.native();
    std::replace(name.begin(), name.end(), '\\', '/');
    path = std::move(name);
  }

  struct stat info{};
  if (::stat(path.c_str(), &info) != 0 || !S_ISREG(info.st_mode)) {
    return {};
  }
#ifdef __APPLE__
  const auto changed = info.st_mtimespec;
#else
  const auto changed = info.st_mtim;
#endif
  return FileKey{std::format("{}:{}:{}:{}:{}", info.st_dev, info.st_ino, changed.tv_sec, changed.tv_nsec, info.st_size), static_cast<std::uint64_t>(info.st_size)};
#endif
}
} // namespace

struct ResourceManager::Cache {
  using Payload = std::variant<Image, SoundBuffer>;

  struct Entry {
    std::string key;
    Payload payload;
    std::size_t bytes;
  };

  std::mutex mutex;
  CacheLimits limits;
  CacheStats stats;
  std::list<Entry> recent;
  std::unordered_map<std::string, std::list<Entry>::iterator> index;

  void erase(std::list<Entry>::iterator it) {
    stats.bytes -= it->bytes;
    --stats.entries;
    ++stats.evictions;
    index.erase(it->key);
    recent.erase(it);
  }

  void trim(bool releaseProject = false) {
    auto it = recent.end();
    while (it != recent.begin() && (releaseProject || stats.entries > limits.entries || stats.bytes > limits.bytes)) {
      --it;
      if (releaseProject && it->key.starts_with(":/")) {
        continue;
      }

      if (std::visit(
              [](const auto& resource) {
                return resource.isShared();
              },
              it->payload)) {
        continue;
      }

      const auto victim = it++;
      erase(victim);
    }
  }

  static bool valid(const Image& image) {
    return !image.isNull();
  }

  // An audio device restart invalidates every old mixer handle.
  static bool valid(const SoundBuffer& sound) {
    return bool(sound);
  }

  // The caller holds mutex through lookup and decode. A second request
  // for an in-flight file always receives the first request's handle.
  template <class T, class Loader>
  T get(const std::string& key, Loader decode, std::size_t cost = 0) {
    if (const auto found = index.find(key); found != index.end()) {
      const auto it = found->second;
      auto resource = std::get<T>(it->payload);
      if (valid(resource)) {
        recent.splice(recent.begin(), recent, it);
        ++stats.hits;
        trim();
        return resource;
      }

      erase(it);
    }

    ++stats.misses;
    auto resource = decode();
    if (!valid(resource)) {
      return {};
    }

    if constexpr (std::is_same_v<T, Image>) {
      cost = resource.rgba8().size();
    }

    recent.push_front({key, resource, cost});
    index.emplace(key, recent.begin());
    stats.bytes += cost;
    ++stats.entries;
    trim();
    return resource;
  }
};

ResourceManager::ResourceManager()
: m_cache(std::make_unique<Cache>()) {}

ResourceManager::~ResourceManager() = default;

void ResourceManager::setCacheLimits(CacheLimits limits) {
  std::scoped_lock lock(m_cache->mutex);
  m_cache->limits = limits;
  m_cache->trim();
}

void ResourceManager::trimCache() {
  std::scoped_lock lock(m_cache->mutex);
  m_cache->trim();
}

ResourceManager::CacheStats ResourceManager::cacheStats() const {
  std::scoped_lock lock(m_cache->mutex);
  return m_cache->stats;
}

void ResourceManager::setBasepath(const std::string_view basepath) {
  if (!m_basePath.empty() && m_basePath == basepath) {
    return;
  }

  m_basePath = basepath;
  m_dataPath = m_basePath / "data";
  m_audioPath = m_basePath / "audio";
  m_bgmPath = m_audioPath / "bgm";
  m_bgsPath = m_audioPath / "bgs";
  m_sePath = m_audioPath / "se";
  m_mePath = m_audioPath / "me";
  m_imgPath = m_basePath / "img";
  m_animationsPath = m_imgPath / "animations";
  m_battlebacks1Path = m_imgPath / "battlebacks1";
  m_battlebacks2Path = m_imgPath / "battlebacks2";
  m_charactersPath = m_imgPath / "characters";
  m_enemiesPath = m_imgPath / "enemies";
  m_facesPath = m_imgPath / "faces";
  m_parallaxesPath = m_imgPath / "parallaxes";
  m_picturesPath = m_imgPath / "pictures";
  m_sv_actorsPath = m_imgPath / "sv_actors";
  m_sv_enemiesPath = m_imgPath / "sv_enemies";
  m_systemPath = m_imgPath / "system";
  m_tilesetsPath = m_imgPath / "tilesets";
  m_titles1Path = m_imgPath / "titles1";
  m_titles2Path = m_imgPath / "titles2";

  std::scoped_lock lock(m_cache->mutex);
  m_cache->trim(true);
}

SoundBuffer ResourceManager::loadSound(fs::path path) const {
  const auto file = identify(path);
  if (!file) {
    return {};
  }

  std::scoped_lock lock(m_cache->mutex);
  // The mixer streams compressed files. Charge their on-disk size.
  return m_cache->get<SoundBuffer>(
      "audio:" + file->id,
      [&] {
        return SoundBuffer(path);
      },
      file->size);
}

SoundBuffer ResourceManager::loadBGM(const std::string_view path) const {
  return loadSound(assetPath(m_bgmPath, path, ".ogg"));
}

SoundBuffer ResourceManager::loadBGS(const std::string_view path) const {
  return loadSound(assetPath(m_bgsPath, path, ".ogg"));
}

SoundBuffer ResourceManager::loadSE(const std::string_view path) const {
  return loadSound(assetPath(m_sePath, path, ".ogg"));
}

bool ResourceManager::validSoundName(std::string_view name) {
  // MV and MZ append the suffix before lookup. A trailing space or dot
  // in the stem is inside the resulting filename.
  return !name.empty() && !name.ends_with('/') && !name.ends_with('\\') && validSheetName(std::string(name) + ".ogg");
}

// Preview a record before its project becomes the active editor project.
// Resolve the same formats, in the same order, as the sound picker.
SoundBuffer ResourceManager::loadSE(const fs::path& project, std::string_view name) const {
  if (project.empty() || !validSoundName(name)) {
    return {};
  }

  const auto relative = "audio/se/" + std::string(name);

  for (const auto* const extension : {".ogg", ".m4a", ".wav", ".mp3", ".flac"}) {
    const auto path = assetPath(project, relative, extension);
    if (!path.empty()) {
      if (auto buffer = loadSound(path)) {
        return buffer;
      }
    }
  }

  return {};
}

SoundBuffer ResourceManager::loadME(const std::string_view path) const {
  return loadSound(assetPath(m_mePath, path, ".ogg"));
}

Image ResourceManager::loadTexture(fs::path path, int hue) {
  const auto file = identify(path);
  if (!file) {
    return {};
  }

  std::scoped_lock lock(m_cache->mutex);
  const auto original = [&] {
    return m_cache->get<Image>(file->id, [&] {
      return Image::loadPNG(path.string());
    });
  };

  hue = ((hue % 360) + 360) % 360;
  if (!hue) {
    return original();
  }

  return m_cache->get<Image>(std::format("{}:hue:{}", file->id, hue), [&] {
    const auto source = original();
    if (source.isNull()) {
      return Image{};
    }

    const auto rgba = source.rgba8();
    std::vector<std::uint8_t> pixels(rgba.begin(), rgba.end());
    rotateHue(pixels, hue);
    return Image::fromRGBA8(source.width(), source.height(), pixels);
  });
}

Image ResourceManager::loadProjectImage(const fs::path& directory, std::string_view filename, int hue) {
  std::error_code error;
  if (!fs::is_directory(fs::symlink_status(directory, error))) {
    return {};
  }

  return loadTexture(assetPath(directory, filename, {}), hue);
}

Image ResourceManager::loadImage(const std::string_view path) {
  return loadTexture(assetPath(m_imgPath, path, ".png"));
}

Image ResourceManager::loadAnimationImage(const std::string_view path) {
  return loadTexture(assetPath(m_animationsPath, path, ".png"));
}

Image ResourceManager::loadBattlebacks1Image(const std::string_view path) {
  return loadTexture(assetPath(m_battlebacks1Path, path, ".png"));
}

Image ResourceManager::loadBattlebacks2Image(const std::string_view path) {
  return loadTexture(assetPath(m_battlebacks2Path, path, ".png"));
}

Image ResourceManager::loadCharacterImage(const std::string_view path) {
  return loadTexture(assetPath(m_charactersPath, path, ".png"));
}

Image ResourceManager::loadEnemyImage(const std::string_view path, const int hue) {
  return loadTexture(assetPath(m_enemiesPath, path, ".png"), hue);
}

Image ResourceManager::loadFaceImage(const std::string_view path) {
  return loadTexture(assetPath(m_facesPath, path, ".png"));
}

Image ResourceManager::loadParallaxImage(const std::string_view path) {
  return loadTexture(assetPath(m_parallaxesPath, path, ".png"));
}

Image ResourceManager::loadPictureImage(const std::string_view path) {
  return loadTexture(assetPath(m_picturesPath, path, ".png"));
}

Image ResourceManager::loadSVActorImage(const std::string_view path) {
  return loadTexture(assetPath(m_sv_actorsPath, path, ".png"));
}

Image ResourceManager::loadSVEnemyImage(const std::string_view path, const int hue) {
  return loadTexture(assetPath(m_sv_enemiesPath, path, ".png"), hue);
}

Image ResourceManager::loadSystemImage(const std::string_view path) {
  return loadTexture(assetPath(m_systemPath, path, ".png"));
}

Image ResourceManager::loadTilesetImage(const std::string_view path) {
  if (path.empty() || !validSheetName(path)) {
    return {};
  }

  return loadTexture(assetPath(m_tilesetsPath, path, ".png")).withFilter(glacier::render::TextureFilter::Nearest);
}

Image ResourceManager::loadTitle1Image(const std::string_view path) {
  return loadTexture(assetPath(m_titles1Path, path, ".png"));
}

Image ResourceManager::loadTitle2Image(const std::string_view path) {
  return loadTexture(assetPath(m_titles2Path, path, ".png"));
}

Image ResourceManager::loadTileMarkers(const int width, const int height) {
  auto atlas = loadEditorTexture("icons/tilemarkers.svg");
  if (width <= 0 || height <= 0) {
    return atlas;
  }

  if (width > 2048 || height > 2048) {
    return {};
  }

  return atlas.rasterized(width * 4, height * 5);
}

Image ResourceManager::loadEditorTexture(std::string_view path, std::optional<glacier::Color> tint) {
  const std::string file = ":/assets/" + std::string(path);
  const bool svg = file.ends_with(".svg");
  const auto key = svg && tint ? file + "#" + std::to_string(tint->toABGR32()) : file;
  std::scoped_lock lock(m_cache->mutex);
  return m_cache->get<Image>(key, [&] {
    return svg ? Image::loadSVG(file, tint) : Image::loadPNG(file);
  });
}

std::vector<std::string> ResourceManager::getDirectoryContents(const std::string& directoryPath, const std::string_view filter) const {
  std::vector<std::string> fileNames;
  std::error_code error;
  for (fs::directory_iterator it(m_basePath / directoryPath, error); !error && it != fs::directory_iterator{}; it.increment(error)) {
    const auto& entry = *it;
    if (!filter.empty() && entry.path().extension().compare(filter) != 0) {
      continue;
    }

    auto filename = entry.path().filename();
    filename = filename.replace_extension();
    const auto path = filename.generic_string();
    fileNames.emplace_back(path);
  }

  return fileNames;
}

std::vector<std::string> ResourceManager::getDirectories(const std::string& directoryPath) const {
  std::vector<std::string> fileNames;
  std::error_code error;
  for (fs::directory_iterator it(m_basePath / directoryPath, error); !error && it != fs::directory_iterator{}; it.increment(error)) {
    const auto& entry = *it;
    if (!entry.is_directory(error)) {
      continue;
    }

    const auto path = entry.path().filename().generic_string();
    fileNames.emplace_back(path);
  }

  return fileNames;
}
