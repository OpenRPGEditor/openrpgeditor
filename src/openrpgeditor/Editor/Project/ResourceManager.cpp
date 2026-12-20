#include "Editor/Project/ResourceManager.hpp"
#include "Editor/Graphics/HueRotation.hpp"
#include <format>
#include <png.h>

using glacier::Image;
namespace fs = std::filesystem;

void ResourceManager::setBasepath(const std::string_view basepath) {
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

  m_loadedTextures.clear();
}

ResourceManager::~ResourceManager() {
  // This runs after the renderer has been destroyed, it has already released any textures that were still alive
  m_loadedTextures.clear();
  m_editorTextures.clear();
}

SoundBuffer ResourceManager::loadSound(std::filesystem::path path) {
#ifndef _WIN32
  auto pathStr = path.generic_string();
  auto pos = pathStr.find('\\');
  while (pos != pathStr.npos) {
    pathStr[pos] = std::filesystem::path::preferred_separator;
    pos = pathStr.find('\\', pos);
  }
  path = pathStr;
#else
  path.make_preferred();
#endif
  std::error_code error;
  if (!fs::is_regular_file(path, error)) {
    return {};
  }

  return SoundBuffer(path);
}
SoundBuffer ResourceManager::loadBGM(const std::string_view path) const { return loadSound((m_bgmPath / path).replace_extension(".ogg")); }

SoundBuffer ResourceManager::loadBGS(const std::string_view path) const { return loadSound((m_bgsPath / path).replace_extension(".ogg")); }

SoundBuffer ResourceManager::loadSE(const std::string_view path) const { return loadSound((m_sePath / path).replace_extension(".ogg")); }

SoundBuffer ResourceManager::loadME(const std::string_view path) const { return loadSound((m_mePath / path).replace_extension(".ogg")); }

Image ResourceManager::loadTexture(std::filesystem::path path, int hue) {
#ifndef _WIN32
  auto pathStr = path.generic_string();
  auto pos = pathStr.find('\\');
  while (pos != pathStr.npos) {
    pathStr[pos] = std::filesystem::path::preferred_separator;
    pos = pathStr.find('\\', pos);
  }
  path = pathStr;
#else
  path.make_preferred();
#endif
  std::error_code error;
  if (!fs::is_regular_file(path, error)) {
    return {};
  }

  hue = ((hue % 360) + 360) % 360;
  const std::string key = hue != 0 ? std::format("{}#hue={}", path.generic_string(), hue) : path.generic_string();
  if (const auto it = m_loadedTextures.find(key); it != m_loadedTextures.end()) {
    return it->second;
  }

  Image ret;
  if (!hue) {
    ret = Image::loadPNG(path.string());
  } else {
    png_image input{};
    input.version = PNG_IMAGE_VERSION;
    if (!png_image_begin_read_from_file(&input, path.string().c_str()))
      return {};
    if (input.width <= 8192 && input.height <= 8192) {
      input.format = PNG_FORMAT_RGBA;
      std::vector<uint8_t> pixels(PNG_IMAGE_SIZE(input));
      if (png_image_finish_read(&input, nullptr, pixels.data(), 0, nullptr)) {
        rotateHue(pixels, hue);
        ret = Image::fromRGBA8(input.width, input.height, pixels);
      }
    }
    png_image_free(&input);
  }
  if (ret.isNull())
    return {};
  m_loadedTextures[key] = ret;
  return ret;
}

Image ResourceManager::loadImage(const std::string_view path) { return loadTexture((m_imgPath / path).replace_extension(".png")); }

Image ResourceManager::loadAnimationImage(const std::string_view path) { return loadTexture((m_animationsPath / path).replace_extension(".png")); }

Image ResourceManager::loadBattlebacks1Image(const std::string_view path) { return loadTexture((m_battlebacks1Path / path).replace_extension(".png")); }

Image ResourceManager::loadBattlebacks2Image(const std::string_view path) { return loadTexture((m_battlebacks2Path / path).replace_extension(".png")); }

Image ResourceManager::loadCharacterImage(const std::string_view path) { return loadTexture((m_charactersPath / path).replace_extension(".png")); }

Image ResourceManager::loadEnemyImage(const std::string_view path, const int hue) { return loadTexture((m_enemiesPath / path).replace_extension(".png"), hue); }

Image ResourceManager::loadFaceImage(const std::string_view path) { return loadTexture((m_facesPath / path).replace_extension(".png")); }

Image ResourceManager::loadParallaxImage(const std::string_view path) { return loadTexture((m_parallaxesPath / path).replace_extension(".png")); }

Image ResourceManager::loadPictureImage(const std::string_view path) { return loadTexture((m_picturesPath / path).replace_extension(".png")); }

Image ResourceManager::loadSVActorImage(const std::string_view path) { return loadTexture((m_sv_actorsPath / path).replace_extension(".png")); }
Image ResourceManager::loadSVEnemyImage(const std::string_view path, const int hue) { return loadTexture((m_sv_enemiesPath / path).replace_extension(".png"), hue); }
Image ResourceManager::loadSystemImage(const std::string_view path) { return loadTexture((m_systemPath / path).replace_extension(".png")); }
Image ResourceManager::loadTilesetImage(const std::string_view path) {
  if (path.empty() || !validSheetName(path))
    return {};
  std::string relative(path);
  std::replace(relative.begin(), relative.end(), '\\', '/');
  auto file = m_tilesetsPath;
  for (const auto& part : std::filesystem::path(relative)) {
    file /= part;
    std::error_code ec;
    if (std::filesystem::is_symlink(file, ec))
      return {};
  }
  file.replace_extension(".png");
  std::error_code ec;
  if (std::filesystem::is_symlink(file, ec))
    return {};
  return loadTexture(file).withFilter(glacier::render::TextureFilter::Nearest);
}

Image ResourceManager::loadTitle1Image(const std::string_view path) { return loadTexture((m_titles1Path / path).replace_extension(".png")); }

Image ResourceManager::loadTitle2Image(const std::string_view path) { return loadTexture((m_titles2Path / path).replace_extension(".png")); }

Image ResourceManager::loadTileMarkers(const int width, const int height) {
  auto atlas = loadEditorTexture("icons/tilemarkers.svg");
  if (width <= 0 || height <= 0)
    return atlas;
  if (width > 2048 || height > 2048)
    return {};
  return atlas.rasterized(width * 4, height * 5);
}

Image ResourceManager::loadEditorTexture(std::string_view path, std::optional<glacier::Color> tint) {
  const std::string file = ":/assets/" + std::string(path);
  const auto key = tint ? file + "#" + std::to_string(tint->toABGR32()) : file;
  if (auto it = m_editorTextures.find(key); it != m_editorTextures.end())
    return it->second;
  auto image = file.ends_with(".svg") ? Image::loadSVG(file, tint) : Image::loadPNG(file);
  if (!image.isNull())
    m_editorTextures.emplace(key, image);
  return image;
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
