#include "Database/Audio.hpp"
#include "Database/CommandPairs.hpp"
#include "Database/CommandParser.hpp"
#include "Database/CommandRows.hpp"
#include "Database/CommandSequence.hpp"
#include "Database/EventCode.hpp"
#include "Database/EventCommands/IEventCommand.hpp"
#include "Utils/SignalSlot.hpp"
#include "Utils/Translation.hpp"
#include <magic_enum/magic_enum.hpp>
#include <nlohmann/json.hpp>
#include <nlohmann/json_fwd.hpp>

#include <cstdlib>
#include <string>
#include <string_view>

namespace {
struct VolumeListener {
  Audio* source{};
  int volume{};
  int calls{};

  void changed(Audio* audio, int value) {
    source = audio;
    volume = value;
    ++calls;
  }
};

bool checkSignals() {
  VolumeListener listener;
  Audio audio;
  auto& changed = audio.volumeModified();
  changed.connect<&VolumeListener::changed>(&listener);
  changed.connect<&VolumeListener::changed>(&listener);
  audio.setVolume(48);
  if (listener.source != &audio || listener.volume != 48 || listener.calls != 1) {
    return false;
  }

  changed.disconnect<&VolumeListener::changed>(&listener);
  emit_signal(changed, &audio, 60);
  changed.connect<&VolumeListener::changed>(&listener);
  changed.disconnect(&listener);
  audio.setVolume(75);
  return listener.calls == 1 && changed.is_empty();
}
} // namespace

int main() {
  if (!checkSignals()) {
    return EXIT_FAILURE;
  }

  using Json = nlohmann::ordered_json;
  auto list = Json::parse(R"([
    {"code":101,"indent":0,"parameters":["",0,0,2]},
    {"code":401,"indent":0,"parameters":["standalone"]},
    {"code":0,"indent":0,"parameters":[]}
  ])",
                          nullptr, false);

  using Pairs = rpgm::CommandPairs;
  for (const auto& pair : Pairs::REGISTRATIONS) {
    const auto child = magic_enum::enum_integer(pair.child);
    const auto parent = magic_enum::enum_integer(pair.parent);
    const auto entry = Pairs::lookup(pair.child);
    if (!entry || entry->parent != pair.parent || entry->role != pair.role) {
      return EXIT_FAILURE;
    }

    if (pair.role == Pairs::Role::Continuation) {
      if (CommandRows::parentCode(child) != parent || Pairs::continuation(pair.parent) != pair.child) {
        return EXIT_FAILURE;
      }
    } else if (CommandRows::parentCode(child) >= 0 || !Pairs::separateEnd(pair.parent)) {
      return EXIT_FAILURE;
    }
  }

  if (Pairs::lookup(EventCode::Event_Dummy) || CommandRows::parentCode(9999) != -1) {
    return EXIT_FAILURE;
  }

  CommandParser parser;
  const auto first = parser.parse(list);
  const auto second = parser.parse(list);
  if (first.size() != 2 || second.size() != first.size()) {
    return EXIT_FAILURE;
  }

  CommandRows rows;
  rows.parse(list);
  const auto* parent = rows.command(0);
  if (parent == nullptr || parent->code() != EventCode::Show_Text || rows.command(1) != parent) {
    return EXIT_FAILURE;
  }

  rpgm::CommandSequence commands(list);
  if (commands.messageText(0) != "standalone" || !commands.erase(1) || list.size() != 1 || !commands.insertionPoint(0)) {
    return EXIT_FAILURE;
  }

  rpgm::i18n::setTranslator([](std::string_view source) {
    return std::string(source) + "!";
  });
  const auto translated = rpgm::i18n::translate("Text");
  rpgm::i18n::setTranslator(nullptr);
  if (translated != "Text!" || rpgm::i18n::translate("Text") != "Text") {
    return EXIT_FAILURE;
  }

  return EXIT_SUCCESS;
}
