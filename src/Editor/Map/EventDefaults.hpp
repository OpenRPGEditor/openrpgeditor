#pragma once
#include <format>
#include <nlohmann/json.hpp>

namespace editor {
inline nlohmann::ordered_json defaultEventPage() {
  using Json = nlohmann::ordered_json;
  return {{"conditions",
           {{"actorId", 1},
            {"actorValid", false},
            {"itemId", 1},
            {"itemValid", false},
            {"selfSwitchCh", "A"},
            {"selfSwitchValid", false},
            {"switch1Id", 1},
            {"switch1Valid", false},
            {"switch2Id", 1},
            {"switch2Valid", false},
            {"variableId", 1},
            {"variableValid", false},
            {"variableValue", 0}}},
          {"directionFix", false},
          {"image", {{"characterIndex", 0}, {"characterName", ""}, {"direction", 2}, {"pattern", 1}, {"tileId", 0}}},
          {"list", Json::array({{{"code", 0}, {"indent", 0}, {"parameters", Json::array()}}})},
          {"moveFrequency", 3},
          {"moveRoute", {{"list", Json::array({{{"code", 0}, {"parameters", Json::array()}}})}, {"repeat", true}, {"skippable", false}, {"wait", false}}},
          {"moveSpeed", 3},
          {"moveType", 0},
          {"priorityType", 1},
          {"stepAnime", false},
          {"through", false},
          {"trigger", 0},
          {"walkAnime", true}};
}

inline nlohmann::ordered_json defaultEvent(int id, int x, int y) {
  return {{"id", id}, {"name", std::format("EV{:03}", id)}, {"note", ""}, {"pages", nlohmann::ordered_json::array({defaultEventPage()})}, {"x", x}, {"y", y}};
}
} // namespace editor
