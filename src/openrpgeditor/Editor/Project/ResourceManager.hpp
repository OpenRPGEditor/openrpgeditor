#pragma once

#include "Editor/Project/Sound.hpp"

#include <map>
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

  void setBasepath(const std::string_view basepath);
  [[nodiscard]] const std::filesystem::path& audioPath() const { return m_audioPath; }
  SoundBuffer loadBGM(std::string_view path) const;
  SoundBuffer loadBGS(std::string_view path) const;
  SoundBuffer loadSE(std::string_view path) const;
  SoundBuffer loadME(std::string_view path) const;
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
  static bool validSheetName(std::string_view name) {
    if (name.empty())
      return true;
    if (name.find(':') != name.npos || name.find('\0') != name.npos)
      return false;
    for (;;) {
      const auto slash = name.find_first_of("/\\");
      const auto part = name.substr(0, slash);
      if (part.empty() || part == "." || part == ".." || part.ends_with(' ') || part.ends_with('.'))
        return false;
      if (slash == name.npos)
        return true;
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
  ResourceManager() = default;
  static SoundBuffer loadSound(std::filesystem::path path);
  glacier::Image loadTexture(std::filesystem::path path, int hue = 0);
  std::map<std::string, glacier::Image> m_loadedTextures{}; // Path, and hue if turned -> texture
  std::map<std::string, glacier::Image> m_editorTextures{}; // Path -> texture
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
