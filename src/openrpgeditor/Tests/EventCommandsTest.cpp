#include "Editor/Map/EventCommands.hpp"
using editor::EventCommandEditor;
using Json = EventCommandEditor::Json;

namespace {
Json command(int code, Json args = Json::array()) { return {{"code", code}, {"indent", 0}, {"parameters", std::move(args)}}; }
} // namespace
int main() {
  auto end = command(0);
  end["extension"] = "preserved";
  Json list = Json::array({end});
  EventCommandEditor editor(list);
  if (editor.erase(0) || editor.move(0, 0) != -1 || !editor.copy(0).empty())
    return 1;
  if (editor.insert(0, command(111, {0, 1, 0})) != 0 || editor.insert(1, command(112)) != 1 || list.size() != 7)
    return 2;
  auto custom = command(811, {3});
  custom["extension"] = {{"name", "test"}};
  if (editor.insert(2, custom) != 2 || list[2]["indent"] != 2 || editor.block(4).first != 1 || editor.block(6).last != 6)
    return 3;
  const auto nested = list;
  if (editor.move(0, 2) != -1 || list != nested || editor.move(4, 7) != 3 || list[3]["code"] != 112 || list[4]["indent"] != 1 || list[4]["extension"] != custom["extension"] || list.back() != end)
    return 4;
  if (editor.move(3, 1) != 1 || list != nested || !editor.erase(6) || list != Json::array({end}))
    return 5;
  const auto choices = command(102, {{"Yes", "No"}, -2, 0, 2, 0});
  if (editor.insert(1, choices) != 0 || editor.block(5).last != 7 || list[5]["code"] != 403 || list[3]["parameters"] != Json::array({1, "No"}))
    return 6;
  if (editor.insert(4, command(355, {"line 1\nline 2\n"})) != 4 || list[6]["code"] != 655 || list[5]["indent"] != 1)
    return 7;
  list[5]["extra"] = true;
  auto script = editor.merged(5);
  if (script["parameters"][0] != "line 1\nline 2\n")
    return 8;
  script["parameters"][0] = "new\r\ntext";
  if (editor.replace(5, script) != 4 || !list[5]["extra"] || list[5]["parameters"][0] != "text" || editor.merged(4)["parameters"][0] != "new\ntext")
    return 9;
  auto block = editor.copy(3);
  if (!editor.erase(1) || editor.insert(0, block) != 0 || editor.copy(0) != block || !editor.erase(0))
    return 10;
  if (editor.insert(0, command(401, {"First\nSecond"})) != 0 || list[0]["code"] != 101 || editor.block(2).first != 0 || editor.merged(2)["parameters"][0] != "First\nSecond")
    return 11;
  if (editor.insert(3, command(401, {"Third"})) != 3 || editor.copy(3).size() != 4 || !editor.erase(1) || list != Json::array({end}))
    return 12;
  if (editor.insert(0, command(301, {0, 1, true, true})) != 0 || list[7]["code"] != 604 || !editor.erase(5))
    return 13;
  if (editor.insert(0, command(301, {0, 1, false, false})) != 0 || editor.copy(0).size() != 1 || !editor.erase(0))
    return 14;
  if (editor.insert(0, command(0)) != -1 || editor.insert(-1, custom) != -1 || editor.insert(0, Json::array({command(111)})) != -1 || editor.insert(0, command(102)) != -1 ||
      list != Json::array({end}))
    return 15;
  for (auto [header, continuation] : {std::pair{205, 505}, {302, 605}, {357, 657}, {108, 408}, {105, 405}}) {
    list = Json::array({command(header), command(continuation), command(continuation), end});
    if (editor.copy(2).size() != 3 || !editor.erase(1) || list != Json::array({end}))
      return 16;
  }
  if (editor.insert(0, choices) != 0 || editor.insert(4, custom) != 4)
    return 17;
  const auto original = list;
  if (editor.replace(0, command(102, {{"Yes"}, 0, 0, 2, 0})) != -1 || list != original)
    return 18;
  if (editor.replace(0, command(102, {{"Accept", "Decline", "Maybe"}, 0, 0, 2, 0})) != 0 || list[3]["parameters"][1] != "Decline" || list[4]["extension"] != custom["extension"] ||
      list[6]["parameters"][1] != "Maybe" || list[8]["code"] != 404)
    return 19;
  if (!editor.erase(0) || editor.insert(0, command(301, {0, 1, false, false})) != 0 || editor.replace(0, command(301, {0, 1, true, false})) != 0 || list[3]["code"] != 602 ||
      editor.replace(0, command(301, {0, 1, false, false})) != 0 || list.size() != 2)
    return 20;
  // A normal click folds/selects a single arm. End selects the final arm
  // backwards, Ctrl includes both arms, and crossing arms is symmetric.
  auto nestedRow = [](int code) {
    auto row = command(code);
    row["indent"] = 1;
    return row;
  };
  list = Json::array({command(111), nestedRow(121), nestedRow(122), nestedRow(0), command(411), nestedRow(123), nestedRow(0), command(412), command(230), end});
  const auto branches = list;
  const auto firstArm = editor.selection(0, 0);
  const auto lastArm = editor.selection(7, 7);
  if (firstArm.first != 0 || firstArm.last != 3 || lastArm.first != 4 || lastArm.last != 7 || editor.foldEnd(0) != 3 || editor.foldEnd(4) != 6 || editor.foldEnd(7) != 7)
    return 21;
  if (editor.copy(firstArm).size() != 2 || editor.copy(lastArm).size() != 1 || editor.copy(editor.selection(7, 7, true)).size() != 8)
    return 22;
  if (editor.copy(editor.selection(2, 1)) != editor.copy(firstArm) || editor.copy(editor.selection(2, 5)) != editor.copy(editor.selection(5, 2)) || editor.selection(5, 2).last != 7)
    return 23;
  if (!editor.erase(lastArm) || list[4]["code"] != 411 || list[5]["code"] != 0 || list[6]["code"] != 412 || list.back() != end)
    return 24;
  if (editor.erase(editor.selection(4, 4)) || !editor.erase(firstArm) || list[1]["code"] != 0 || list[2]["code"] != 411)
    return 25;
  list = branches;
  if (editor.erase(editor.selection(3, 3)) || editor.erase(editor.selection(9, 9)) || !editor.erase(editor.selection(9, 5)) || list != Json::array({end}))
    return 26;
  if (editor.insert(0, choices) != 0 || editor.insert(2, custom) != 2 || editor.insert(5, custom) != 5 || editor.foldEnd(1) != 3 || editor.foldEnd(4) != 6)
    return 27;
  if (editor.copy(editor.selection(4, 4)).size() != 1 || editor.copy(editor.selection(4, 4, true)).size() != 10 || !editor.erase(editor.selection(2, 5)) || list != Json::array({end}))
    return 28;
  return 0;
}
