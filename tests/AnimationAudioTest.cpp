#include "Editor/Graphics/AnimationAudio.hpp"
#include "Editor/Database/AnimationTimeline.hpp"
#include "Editor/Database/DatabasePageEditor.hpp"
#include "Editor/Project/ResourceManager.hpp"

#include <chrono>
#include <filesystem>
#include <fstream>
#include <string>

#include "Editor/Project/Sound.hpp"
#include "glacier/render/platform/RenderWindow.hpp"
#include <ios>
#include <nlohmann/json.hpp>
#include <nlohmann/json_fwd.hpp>
#include <print>
#include <system_error>
#include <utility>

#define CHECK(condition)                                                                                                                                                                               \
  if (failed(static_cast<bool>(condition), #condition, __LINE__)) {                                                                                                                                    \
    return 1;                                                                                                                                                                                          \
  }

namespace {
namespace fs = std::filesystem;
using Json = nlohmann::ordered_json;
using Clock = std::chrono::steady_clock;

bool failed(bool success, const char* expression, int line) {
  if (!success) {
    std::println("Line {} failed {}", line, expression);
  }

  return !success;
}

struct Project {
  explicit Project(fs::path directory)
  : root(std::move(directory)) {}

  Project(const Project&) = delete;
  Project(Project&&) = delete;
  Project& operator=(const Project&) = delete;
  Project& operator=(Project&&) = delete;

  fs::path root;

  ~Project() {
    AudioDevice::shutdown();
    std::error_code error;
    fs::remove_all(root, error);
  }
};

// Two seconds of mono PCM. Playback assertions do not depend on a sleep or
// the scheduling of the dummy device's audio thread.
bool writeSound(const fs::path& path) {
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

int orderAndMix(const fs::path& root) {
  const auto timings = Json::parse(R"([
    {"frame":3,"se":{"name":"Impact","volume":101,"pitch":200,"pan":-101}},
    {"frame":1,"se":{"name":"Tone","volume":65,"pitch":75,"pan":25}},
    {"frame":1,"se":{"name":"Echo","volume":0,"pitch":25,"pan":101}},
    {"frame":2,"se":{"name":"Synth"}},
    {"frame":-1,"se":{"name":"Skip"}},
    {"frame":0,"se":{"name":"../Escape"}},
    {"frame":0,"se":{"name":""}},false,null
  ])",
                                   nullptr, false);

  for (const bool cells : {false, true}) {
    editor::AnimationAudio audio;
    Json record = {{cells ? "timings" : "soundTimings", timings}};

    if (cells) {
      record.emplace("frames", Json::array());
    }

    audio.load(root, record);
    const auto& cues = audio.cues();
    CHECK(cues.size() == 4 && audio.lastFrame() == 3);
    CHECK(cues.at(0).name == "Tone" && cues.at(0).frame == 1 && cues.at(0).volume == 65 && cues.at(0).pitch == 75 && cues.at(0).pan == 25);
    CHECK(cues.at(1).name == "Echo" && cues.at(1).volume == 0 && cues.at(1).pitch == 50 && cues.at(1).pan == 100);
    CHECK(cues.at(2).name == "Synth" && cues.at(2).volume == 90 && cues.at(2).pitch == 100 && cues.at(2).pan == 0);
    CHECK(cues.at(3).volume == 100 && cues.at(3).pitch == 150 && cues.at(3).pan == -100);
    audio.play(0, 0);
    CHECK(!audio.playing());
    audio.play(1, 3);
    CHECK(audio.playing());
    audio.stop();
    CHECK(!audio.playing());
    audio.load(root, Json{{"soundTimings", Json::array({{{"frame", 0}, {"se", {{"name", "Tone"}}}}, {{"frame", 0}, {"se", {{"name", "Tone"}}}}})}});
    audio.play(0, 0);
    CHECK(audio.playing(0) && audio.playing(1));
    audio.setMuted({0});
    CHECK(!audio.playing(0) && audio.playing(1));
    audio.setMuted({0, 1});
    CHECK(!audio.playing());
    audio.play(0, 0);
    CHECK(!audio.playing());
    audio.setMuted({});
    CHECK(!audio.playing());
    audio.play(0, 0);
    CHECK(audio.playing(0) && audio.playing(1));
    audio.load(root, Json{{"timings", false}});
    CHECK(audio.cues().empty());
  }

  return 0;
}

int playRecord(const fs::path& root) {
  const auto records = Json::parse(R"([null,
    {"id":1,"name":"Tone","soundTimings":[{"frame":0,"se":{"name":"Tone"}},{"frame":2,"se":{"name":"Tone","pitch":115,"pan":-25}}],"flashTimings":[]},
    {"id":2,"name":"Cells","frames":[[],[],[]],"timings":[{"frame":0,"se":{"name":"Tone"}},{"frame":2,"se":{"name":"Tone"}}]}
  ])",
                                   nullptr, false);
  std::ofstream(root / "data" / "Animations.json") << records;
  std::ofstream(root / "Game.rmmzproject") << "RPGMZ 1.0.0";

  editor::DatabasePageEditor page;
  page.setGeometry({.x = 10, .y = 20, .width = 850, .height = 520});
  page.pages().setDirectory(root / "data");
  page.open(9);
  auto* timeline = dynamic_cast<editor::AnimationTimeline*>(page.findChild("animationTimeline"));
  CHECK(timeline && !page.playingSounds());
  const auto start = Clock::now();
  timeline->setPlaying(true);
  CHECK(page.playingSounds());
  page.filter("Tone", true);
  CHECK(timeline->isPlaying() && page.playingSounds());
  page.filter("unmatched", true);
  CHECK(!timeline->isPlaying() && !page.playingSounds());
  page.filter("Tone", true);
  timeline->setPlaying(true);
  CHECK(page.playingSounds());
  timeline->setPlaying(false);
  CHECK(!page.playingSounds());
  timeline->setPlaying(true);
  CHECK(!page.playingSounds());
  timeline->advance(start);
  timeline->advance(start + std::chrono::milliseconds(33));
  CHECK(timeline->frame() == 1 && !page.playingSounds());
  timeline->advance(start + std::chrono::milliseconds(34));
  CHECK(timeline->frame() == 2);
  CHECK(page.playingSounds());
  CHECK(timeline->handleEvent({.type = glacier::render::InputEventType::KeyEscape}));
  CHECK(!page.playingSounds());
  timeline->setFrame(0);
  CHECK(!page.playingSounds());
  timeline->setPlaying(true);
  CHECK(page.playingSounds());

  page.filter("Cells", true);
  CHECK(!timeline->isPlaying() && !page.playingSounds());
  timeline->setPlaying(true);
  CHECK(page.playingSounds());
  timeline->advance(start);
  timeline->advance(start + std::chrono::milliseconds(66));
  CHECK(timeline->frame() == 0);
  timeline->advance(start + std::chrono::milliseconds(67));
  CHECK(timeline->frame() == 1);
  timeline->advance(start + std::chrono::milliseconds(220));
  CHECK(!timeline->isPlaying() && timeline->frame() == 2 && page.playingSounds());
  timeline->setFrame(0);
  CHECK(!page.playingSounds());
  timeline->setPlaying(true);
  CHECK(page.playingSounds());
  page.filter("unmatched", true);
  CHECK(!page.playingSounds());
  CHECK(!page.pages().isModified());
  return 0;
}
} // namespace

int main() {
  std::error_code error;
  const auto root = fs::current_path(error) / ("ore-animation-audio-" + std::to_string(Clock::now().time_since_epoch().count()));
  CHECK(!error && fs::create_directory(root, error));
  const Project fixture{root};
  CHECK(fs::create_directory(root / "data", error));
  CHECK(fs::create_directories(root / "audio" / "se", error));
  const auto file = root / "audio" / "se" / "Tone.wav";
  CHECK(writeSound(file));

  auto& resources = *ResourceManager::instance();
  resources.setBasepath((root / "different").string());
  CHECK(orderAndMix(root) == 0);
  const auto buffer = resources.loadSound(file);
  CHECK(buffer && resources.loadSE(root, "Tone") == buffer);
  CHECK(resources.loadSE(root, "Tone.wav") == buffer);
  CHECK(!resources.loadSE(root, "../Tone.wav"));
  CHECK(!resources.loadSE("Tone"));
  for (const auto* const stem : {"Tone ", "Tone."}) {
    CHECK(writeSound(file.parent_path() / (std::string(stem) + ".wav")));
    CHECK(resources.loadSE(root, stem));
  }
  CHECK(playRecord(root) == 0);
  CHECK(resources.audioPath() == root / "different" / "audio");
  return 0;
}
