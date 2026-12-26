#pragma once

#include "Editor/Project/Sound.hpp"

#include <cstddef>
#include <memory>
#include <string>

#include "glacier/core/Image.hpp"

#include <optional>

class ResourceManager {
public:
  ResourceManager(ResourceManager&) = delete;
  ResourceManager(ResourceManager&&) = delete;
  ResourceManager& operator=(ResourceManager&) = delete;
  ResourceManager& operator=(ResourceManager&&) = delete;
  ~ResourceManager();

  struct CacheLimits {
    std::size_t entries{512};
    std::size_t bytes{256 * 1024 * 1024};
  };

  struct CacheStats {
    std::size_t entries{};
    std::size_t bytes{};
    std::size_t hits{};
    std::size_t misses{};
    std::size_t evictions{};
  };

  // Limits cover retained entries. Live image views and playing sounds pin
  // their payload until released. Recheck on every access or call trimCache.
  void setCacheLimits(CacheLimits limits);
  void trimCache();
  [[nodiscard]] CacheStats cacheStats() const;

  void setBasepath(const std::string_view basepath);

  [[nodiscard]] const std::filesystem::path& audioPath() const {
    return m_audioPath;
  }

  [[nodiscard]] const std::filesystem::path& imagePath() const {
    return m_imgPath;
  }

  SoundBuffer loadSound(std::filesystem::path path) const;
  SoundBuffer loadBGM(std::string_view path) const;
  SoundBuffer loadBGS(std::string_view path) const;
  SoundBuffer loadSE(std::string_view path) const;
  [[nodiscard]] SoundBuffer loadSE(const std::filesystem::path& project, std::string_view name) const;
  SoundBuffer loadME(std::string_view path) const;
  glacier::Image loadProjectImage(const std::filesystem::path& directory, std::string_view filename, int hue = 0);
  glacier::Image loadImage(std::string_view path);
  glacier::Image loadAnimationImage(std::string_view path);
  glacier::Image loadBattlebacks1Image(std::string_view path);
  glacier::Image loadBattlebacks2Image(std::string_view path);
  glacier::Image loadCharacterImage(std::string_view path);
  // An enemy's battler, its hue turned by @p hue degrees as the game does
  glacier::Image loadEnemyImage(std::string_view path, int hue = 0);
  glacier::Image loadFaceImage(std::string_view path);
  glacier::Image loadParallaxImage(std::string_view path);
  glacier::Image loadPictureImage(std::string_view path);
  glacier::Image loadSVActorImage(std::string_view path);
  glacier::Image loadSVEnemyImage(std::string_view path, int hue = 0);
  glacier::Image loadSystemImage(std::string_view path);

  // Sheet flags belong to the filename. A folder can also start with ! or $.
  [[nodiscard]] static constexpr std::string_view characterPrefix(std::string_view path) noexcept {
    const auto slash = path.find_last_of("/\\");
    const auto name = slash == path.npos ? path : path.substr(slash + 1);
    return name.substr(0, name.find_first_not_of("!$"));
  }

  [[nodiscard]] static bool validSoundName(std::string_view name);

  static bool validSheetName(std::string_view name) {
    if (name.empty()) {
      return true;
    }

    if (name.find(':') != name.npos || name.find('\0') != name.npos) {
      return false;
    }

    for (;;) {
      const auto slash = name.find_first_of("/\\");
      const auto part = name.substr(0, slash);
      if (part.empty() || part == "." || part == ".." || part.ends_with(' ') || part.ends_with('.')) {
        return false;
      }

      if (slash == name.npos) {
        return true;
      }

      name.remove_prefix(slash + 1);
    }
  }

  glacier::Image loadTilesetImage(std::string_view path);
  glacier::Image loadTitle1Image(std::string_view path);
  glacier::Image loadTitle2Image(std::string_view path);
  glacier::Image loadEditorTexture(std::string_view path, std::optional<glacier::Color> tint = {});
  glacier::Image loadTileMarkers(int width, int height);

  static ResourceManager* instance() {
    static ResourceManager instance;
    return &instance;
  }

  [[nodiscard]] std::vector<std::string> getDirectoryContents(const std::string& directoryPath, std::string_view filter = {}) const;
  std::vector<std::string> getDirectories(const std::string& directoryPath) const;

private:
  ResourceManager();
  struct Cache;
  std::unique_ptr<Cache> m_cache;
  glacier::Image loadTexture(std::filesystem::path path, int hue = 0);
  std::filesystem::path m_basePath{};
  std::filesystem::path m_dataPath{};
  std::filesystem::path m_audioPath{};
  std::filesystem::path m_bgmPath{};
  std::filesystem::path m_bgsPath{};
  std::filesystem::path m_sePath{};
  std::filesystem::path m_mePath{};
  std::filesystem::path m_imgPath{};
  std::filesystem::path m_animationsPath{};
  std::filesystem::path m_battlebacks1Path{};
  std::filesystem::path m_battlebacks2Path{};
  std::filesystem::path m_charactersPath{};
  std::filesystem::path m_enemiesPath{};
  std::filesystem::path m_facesPath{};
  std::filesystem::path m_parallaxesPath{};
  std::filesystem::path m_picturesPath{};
  std::filesystem::path m_sv_actorsPath{};
  std::filesystem::path m_sv_enemiesPath{};
  std::filesystem::path m_systemPath{};
  std::filesystem::path m_tilesetsPath{};
  std::filesystem::path m_titles1Path{};
  std::filesystem::path m_titles2Path{};
};
