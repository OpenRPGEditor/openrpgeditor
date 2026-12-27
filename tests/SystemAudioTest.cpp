#include "AudioFixture.hpp"
#include "Editor/Database/DatabasePages.hpp"
#include "Editor/Database/SystemController.hpp"
#include "Editor/Database/SystemRecords.hpp"
#include "Editor/Picker/AudioPicker.hpp"
#include "Editor/Project/ResourceManager.hpp"
#include "Editor/Project/Sound.hpp"
#include "glacier/core/Theme.hpp"
#include "glacier/core/Types.hpp"
#include "glacier/render/platform/RenderWindow.hpp"
#include "glacier/render/Renderer.hpp"
#include "glacier/render/RenderTypes.hpp"
#include "glacier/util/Utilities.hpp"
#include "glacier/widgets/core/Widget.hpp"
#include "glacier/widgets/input/Dial.hpp"
#include "glacier/widgets/input/SpinBox.hpp"
#include "glacier/widgets/views/TableView.hpp"
#include <array>
#include <bit>
#include <chrono>
#include <cmath>
#include <filesystem>
#include <format>
#include <fstream>
#include <ios>
#include <print>
#include <SDL3/SDL_audio.h>
#include <SDL3/SDL_hints.h>
#include <string_view>
#include <system_error>
#include <thread>

namespace {
namespace fs = std::filesystem;
using Clock = std::chrono::steady_clock;

bool diskDriver() {
  for (int index = 0; index < SDL_GetNumAudioDrivers(); ++index) {
    if (std::string_view(SDL_GetAudioDriver(index)) == "disk") {
      return true;
    }
  }

  return false;
}

bool checkStereo(const fs::path& file, int pan, int rate) {
  std::ifstream input(file, std::ios::binary);
  std::array<char, sizeof(float) * 2> bytes{};
  double left = 0;
  double right = 0;
  // Skip leading silence and the first 50 ms while the mixer applies the live settings.
  const int settle = rate / 20;
  const int window = rate / 10;
  int frames = 0;
  int crossings = 0;
  int firstCrossing = 0;
  int lastCrossing = 0;
  float previous = 0;
  while (frames < settle + window && input.read(bytes.data(), bytes.size())) {
    const auto [first, second] = std::bit_cast<std::array<float, 2>>(bytes);
    const float signal = pan > 0 ? second : first;
    if (frames == 0 && std::abs(signal) < .001F) {
      continue;
    }

    ++frames;
    if (frames <= settle) {
      continue;
    }

    left += first * first;
    right += second * second;
    if (previous < 0 && signal >= 0) {
      if (crossings == 0) {
        firstCrossing = frames;
      }

      lastCrossing = frames;
      ++crossings;
    }

    previous = signal;
  }

  if (frames != settle + window || crossings < 2) {
    return false;
  }

  left = std::sqrt(left / window);
  right = std::sqrt(right / window);
  const double frequency = static_cast<double>(crossings - 1) * rate / (lastCrossing - firstCrossing);
  std::println("System pan {} L/R RMS {} / {}, {} Hz", pan, left, right, frequency);
  // The 8-bit fixture swings 32 counts around 128. Allow for filtering of the square wave at resampling.
  constexpr double expectedLevel = (32.0 / 128) * .60;
  constexpr double expectedPitch = 400 * 1.25;
  if (std::abs(frequency - expectedPitch) > 2 || std::abs(std::hypot(left, right) - expectedLevel) > .01) {
    return false;
  }

  if (pan == 0) {
    return left > .01 && std::abs(left - right) < left * .02;
  }

  return pan < 0 ? left > .01 && right < .00001 : right > .01 && left < .00001;
}

bool preview(editor::SystemRecords& panel, glacier::render::Renderer& renderer, const fs::path& recording, int pan, bool disk) {
  using enum glacier::render::InputEventType;
  constexpr glacier::Rect viewport{.width = 1120, .height = 800};
  const auto* table = dynamic_cast<const glacier::TableView*>(panel.findChild("music"));
  if (table == nullptr || table->rowCount() != 1) {
    return false;
  }

  auto cell = table->rowRect(0);
  cell.width = table->columnWidth(0);
  const auto point = glacier::util::rectCenter(cell);
  for (const auto type : {MouseMove, MouseDown, MouseUp}) {
    panel.handle({.type = type, .x = point.x, .y = point.y, .button = 1, .clicks = 2}, viewport);
  }

  auto* picker = dynamic_cast<editor::AudioPicker*>(panel.activeDialog());
  if (picker == nullptr) {
    return false;
  }

  const auto theme = glacier::Theme::glacier();
  renderer.beginFrame(theme);
  picker->render(renderer, theme);
  renderer.endFrame(false);
  glacier::Vec2 pointer{};
  const auto move = [&](std::string_view name) {
    const auto* target = dynamic_cast<const glacier::Widget*>(picker->findChild(name));
    if (target == nullptr || !target->isEnabled()) {
      return false;
    }

    pointer = glacier::util::rectCenter(target->geometry());
    return panel.handleDialog({.type = MouseMove, .x = pointer.x, .y = pointer.y}, viewport);
  };

  const auto click = [&](std::string_view name) {
    if (!move(name)) {
      return false;
    }

    return panel.handleDialog({.type = MouseDown, .x = pointer.x, .y = pointer.y, .button = 1}, viewport) &&
           panel.handleDialog({.type = MouseUp, .x = pointer.x, .y = pointer.y, .button = 1}, viewport);
  };

  const auto* dial = dynamic_cast<const glacier::Dial*>(picker->findChild("panDial"));
  if (!move("pan") || !panel.handleDialog({.type = MouseWheel, .y = static_cast<float>(pan)}, viewport) || dial == nullptr || dial->value() != static_cast<float>(pan) ||
      picker->audio().at("pan") != pan) {
    std::println("Pan wheel failed at {}", pan);
    return false;
  }

  if (disk && !SDL_SetHintWithPriority(SDL_HINT_AUDIO_DISK_OUTPUT_FILE, recording.string().c_str(), SDL_HINT_OVERRIDE)) {
    return false;
  }

  if (!click("play") || !picker->isPlaying()) {
    std::println("Play failed");
    return false;
  }

  // Both directions of the dial/number connection must stay live during playback.
  const auto* volume = dynamic_cast<const glacier::Dial*>(picker->findChild("volumeDial"));
  const auto* pitch = dynamic_cast<const glacier::SpinBox*>(picker->findChild("pitch"));
  if (volume == nullptr || pitch == nullptr || !move("volume") || !panel.handleDialog({.type = MouseWheel, .y = -30}, viewport) || volume->value() != 60 || picker->audio().at("volume") != 60 ||
      !move("pitchDial") || !panel.handleDialog({.type = MouseWheel, .y = 25}, viewport) || pitch->value() != 125 || picker->audio().at("pitch") != 125 || !picker->isPlaying()) {
    std::println("Live mixer controls failed");
    return false;
  }

  SDL_AudioSpec format{};
  if (disk) {
    if (!SDL_GetAudioDeviceFormat(SDL_AUDIO_DEVICE_DEFAULT_PLAYBACK, &format, nullptr) || format.format != SDL_AUDIO_F32 || format.channels != 2) {
      return false;
    }

    // The disk driver writes interleaved stereo. Collect a quarter-second before stopping.
    const auto target = static_cast<unsigned>(format.freq) * sizeof(float) * 2 / 4;
    std::error_code error;
    for (int attempt = 0; attempt < 200; ++attempt) {
      const auto size = fs::file_size(recording, error);
      if (!error && size >= target) {
        break;
      }

      std::this_thread::sleep_for(std::chrono::milliseconds(5));
    }
  }

  if (!picker->isPlaying() || !click("stop")) {
    return false;
  }

  for (int attempt = 0; attempt < 100 && picker->isPlaying(); ++attempt) {
    std::this_thread::sleep_for(std::chrono::milliseconds(5));
  }

  if (picker->isPlaying() || !click("play") || !picker->isPlaying() || !panel.handleDialog({.type = KeyEscape}, viewport) || picker->isPlaying() || panel.activeDialog() != nullptr) {
    std::println("Stop, replay or cancel failed");
    return false;
  }

  AudioDevice::shutdown();
  return !disk || checkStereo(recording, pan, format.freq);
}
} // namespace

int main() {
  const bool disk = diskDriver();
  if (!SDL_SetHintWithPriority(SDL_HINT_AUDIO_DRIVER, disk ? "disk" : "dummy", SDL_HINT_OVERRIDE)) {
    return 1;
  }

  if (!disk) {
    std::println("SDL disk driver unavailable. Testing buttons without PCM capture.");
  }

  std::error_code error;
  const auto root = fs::temp_directory_path(error) / std::format("ore-system-audio-{}", Clock::now().time_since_epoch().count());
  if (error || !fs::create_directory(root, error)) {
    return 2;
  }

  const fixture::Project project{root};
  if (!fs::create_directories(root / "audio/bgm", error) || !fs::create_directory(root / "data", error) || !fixture::writeSound(root / "audio/bgm/Tone.wav")) {
    return 3;
  }

  std::ofstream(root / "data/System.json") << R"({"titleBgm":{"name":"Tone","pan":0,"pitch":100,"volume":90}})";
  ResourceManager::instance()->setBasepath(root.string());
  editor::DatabasePages pages;
  pages.setDirectory(root / "data");
  if (!pages.select(editor::SystemController::SYSTEM)) {
    return 4;
  }

  glacier::render::Renderer renderer({.backend = glacier::render::BackendType::Null, .initialWidth = 1120, .initialHeight = 800});
  editor::SystemRecords panel(pages);
  panel.setGeometry({.width = 1120, .height = 800});
  panel.refresh();
  for (int pan : {0, -100, 100}) {
    if (!preview(panel, renderer, root / std::format("{}.raw", pan), pan, disk) || pages.isModified()) {
      return 5;
    }
  }
}
