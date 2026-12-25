#include "Editor/Project/ResourceManager.hpp"
#include "Editor/Project/Sound.hpp"

#include <chrono>
#include <cmath>
#include <fstream>
#include <iostream>
#include <SDL3/SDL_audio.h>
#include <SDL3/SDL_hints.h>
#include <SDL3/SDL_init.h>
#include <string_view>
#include <thread>
#include <utility>

namespace {
struct Fixture {
  std::filesystem::path path = std::filesystem::temp_directory_path() / ("ore-audio-" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()) + ".wav");
  std::filesystem::path recording = path.string() + ".raw";

  // 8-bit PCM at 8 kHz. For stereo input use different frequencies on the two channels.
  void writeTone(int channels, int frames) const {
    std::ofstream out(path, std::ios::binary);
    auto littleEndian = [&](int value, int bytes) {
      for (int i = 0; i < bytes; ++i) {
        out.put(char((value >> (i * 8)) & 255));
      }
    };

    out << "RIFF";
    littleEndian(36 + frames * channels, 4);
    out << "WAVEfmt ";
    littleEndian(16, 4);
    littleEndian(1, 2);
    littleEndian(channels, 2);
    littleEndian(8000, 4);
    littleEndian(8000 * channels, 4);
    littleEndian(channels, 2);
    littleEndian(8, 2);
    out << "data";
    littleEndian(frames * channels, 4);
    for (int i = 0; i < frames; ++i) {
      out.put(char(i % 20 < 10 ? 96 : 160));
      if (channels == 2) {
        out.put(char(i % 10 < 5 ? 96 : 160));
      }
    }
  }

  ~Fixture() {
    AudioDevice::shutdown();
    std::error_code error;
    std::filesystem::remove(path, error);
    std::filesystem::remove(recording, error);
  }
};
} // namespace

#define CHECK(condition)                                                                                                                                                                               \
  do {                                                                                                                                                                                                 \
    if (!(condition)) {                                                                                                                                                                                \
      std::cerr << "Audio device check failed at line " << __LINE__ << ": " #condition "\n";                                                                                                           \
      return 1;                                                                                                                                                                                        \
    }                                                                                                                                                                                                  \
  } while (false)

int main() {
  using std::chrono_literals::operator""ms;
  CHECK(SDL_SetHintWithPriority(SDL_HINT_AUDIO_DRIVER, "dummy", SDL_HINT_OVERRIDE));
  CHECK(SDL_SetHintWithPriority(SDL_HINT_VIDEO_DRIVER, "invalid", SDL_HINT_OVERRIDE));
  Fixture fixture;
  fixture.writeTone(1, 16000);
  CHECK(!SoundBuffer(fixture.path));
  CHECK(AudioDevice::initialize());
  CHECK(AudioDevice::initialize());
  CHECK(SDL_WasInit(SDL_INIT_AUDIO | SDL_INIT_VIDEO) == SDL_INIT_AUDIO);
  auto& resources = *ResourceManager::instance();
  const auto buffer = resources.loadSound(fixture.path);
  CHECK(resources.loadSound(fixture.path) == buffer);
  CHECK(buffer && buffer.channels() == 1);
  Sound sound(buffer);
  sound.setVolume(55);
  sound.setPitch(1.25f);
  sound.setPan(-0.5f);
  sound.play();
  Sound moved(std::move(sound));
  CHECK(moved.volume() == 55 && moved.pitch() == 1.25f && moved.pan() == -0.5f);
  CHECK(!sound.isPlaying() && moved.isPlaying());
  moved.stop();
  for (int i = 0; i < 100 && moved.isPlaying(); ++i) {
    std::this_thread::sleep_for(5ms);
  }

  CHECK(!moved.isPlaying());
  moved.play();
  CHECK(moved.isPlaying());
  AudioDevice::shutdown();
  AudioDevice::shutdown();
  CHECK(!SDL_WasInit(SDL_INIT_AUDIO | SDL_INIT_VIDEO));
  CHECK(!buffer && !moved.isPlaying());
  CHECK(AudioDevice::initialize());
  moved.play();
  CHECK(!buffer && !moved.isPlaying());
  const auto reopened = resources.loadSound(fixture.path);
  CHECK(reopened && reopened != buffer && reopened == resources.loadSound(fixture.path));
  moved = Sound(reopened);
  moved.play();
  CHECK(moved.isPlaying());
  CHECK(!SDL_WasInit(SDL_INIT_VIDEO));
  AudioDevice::shutdown();

  // Record the final stereo stream without opening a physical playback device.
  bool diskAvailable = false;
  for (int i = 0; i < SDL_GetNumAudioDrivers(); ++i) {
    if (std::string_view(SDL_GetAudioDriver(i)) == "disk") {
      diskAvailable = true;
    }
  }

  if (!diskAvailable) {
    std::cout << "Skipping pan capture because SDL was built without its disk driver.\n";
    return 0;
  }

  CHECK(SDL_SetHintWithPriority(SDL_HINT_AUDIO_DRIVER, "disk", SDL_HINT_OVERRIDE));
  CHECK(SDL_SetHintWithPriority(SDL_HINT_AUDIO_DISK_OUTPUT_FILE, fixture.recording.string().c_str(), SDL_HINT_OVERRIDE));
  for (int channels : {1, 2}) {
    fixture.writeTone(channels, 800);
    for (int pan : {-1, 0, 1}) {
      CHECK(AudioDevice::initialize());
      SDL_AudioSpec spec{};
      CHECK(SDL_GetAudioDeviceFormat(SDL_AUDIO_DEVICE_DEFAULT_PLAYBACK, &spec, nullptr));
      CHECK(spec.format == SDL_AUDIO_F32 && spec.channels == 2);
      SoundBuffer tone(fixture.path);
      CHECK(tone.channels() == channels);
      Sound preview(tone);
      preview.setPan(float(pan));
      preview.play();
      for (int i = 0; i < 400 && preview.isPlaying(); ++i) {
        std::this_thread::sleep_for(5ms);
      }

      CHECK(!preview.isPlaying());
      AudioDevice::shutdown();
      std::ifstream in(fixture.recording, std::ios::binary);
      double left = 0;
      double right = 0;
      int frames = 0;
      float frame[2]{};
      while (in.read(reinterpret_cast<char*>(frame), sizeof(frame))) {
        left += frame[0] * frame[0];
        right += frame[1] * frame[1];
        ++frames;
      }

      CHECK(frames > 0);
      left = std::sqrt(left / frames);
      right = std::sqrt(right / frames);
      std::cout << channels << " channel(s), pan " << pan << ", L/R RMS " << left << "/" << right << "\n";
      if (pan < 0) {
        CHECK(left > 0.01 && right < 0.00001);
      } else if (pan > 0) {
        CHECK(right > 0.01 && left < 0.00001);
      } else {
        CHECK(left > 0.01 && std::abs(left - right) < left * 0.02);
      }
    }
  }

  return 0;
}
