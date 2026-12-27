#ifndef ORE_TEST_AUDIO_FIXTURE_HPP
#define ORE_TEST_AUDIO_FIXTURE_HPP

#include "Editor/Project/Sound.hpp"
#include <filesystem>
#include <fstream>
#include <ios>
#include <system_error>
#include <utility>

namespace fixture {
struct Project {
  explicit Project(std::filesystem::path directory)
  : root(std::move(directory)) {}

  Project(const Project&) = delete;
  Project(Project&&) = delete;
  Project& operator=(const Project&) = delete;
  Project& operator=(Project&&) = delete;

  std::filesystem::path root;

  ~Project() {
    AudioDevice::shutdown();
    std::error_code error;
    std::filesystem::remove_all(root, error);
  }
};

// Two seconds of mono 400 Hz PCM at 8 kHz.
inline bool writeSound(const std::filesystem::path& path) {
  std::ofstream output(path, std::ios::binary);
  const auto write = [&](unsigned value, unsigned bytes) {
    for (unsigned index = 0; index < bytes; ++index) {
      output.put(static_cast<char>((value >> (index * 8)) & 255U));
    }
  };

  constexpr int samples = 16000;
  output << "RIFF";
  write(36 + samples, 4);
  output << "WAVEfmt ";
  write(16, 4);
  write(1, 2);
  write(1, 2);
  write(8000, 4);
  write(8000, 4);
  write(1, 2);
  write(8, 2);
  output << "data";
  write(samples, 4);

  for (int index = 0; index < samples; ++index) {
    output.put(static_cast<char>(index % 20 < 10 ? 96 : 160));
  }

  return output.flush().good();
}

} // namespace fixture

#endif
