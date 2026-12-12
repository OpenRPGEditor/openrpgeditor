#pragma once
#include "Editor/Widgets/ObjectPicker.hpp"
#include "Editor/Widgets/VariableSwitchPicker.hpp"
#include "Database/Actor.hpp"
#include "Database/Event.hpp"
#include "Database/EventCommands/MovementRoute/Jump.hpp"
#include "Database/Map.hpp"
#include "Database/State.hpp"
#include "Editor/Project/Import/LCF_Importer.hpp"
#include "imgui.h"

struct MainWindow;
class LibLCF {
public:
  explicit LibLCF(MainWindow* parent)
  : m_parent(parent) {}
  void loadLCFProject(const std::filesystem::path& path);
  void draw();
  [[nodiscard]] bool isOpen() const { return m_isOpen; }
  void open() { m_isOpen = true; }

  std::shared_ptr<IEventCommand> Comment(std::string codeName, std::string text, int indent);
  void attachToCommand(const std::string& text);

  void convertEvent(Event* event, const lcf::rpg::Event& ev);
  void convertPage(EventPage* page, const lcf::rpg::EventPage& evPage);
  void processJumpParameters(int32_t code, std::shared_ptr<IEventCommand>& list);
  std::shared_ptr<IEventCommand> createCommand(int32_t code, int32_t indent, const lcf::DBArray<int32_t>& data, std::string& string);
  void convertCommands(TrackedVector<std::shared_ptr<IEventCommand>>* r_cmds, const std::vector<lcf::rpg::EventCommand>& s_cmds);
  std::shared_ptr<IEventCommand> convertMovementCommand(lcf::rpg::MoveCommand moveCmd, int32_t indent);
  void convertPageConditions();

  MoveType getMoveType(int32_t move_type);
  MovementFrequency getMoveFrequency(int32_t move_freq);
  Direction getDirection(int32_t direction);
  lcf::rpg::MoveCommand DecodeMove(lcf::DBArray<int32_t>::const_iterator& it);
  int DecodeInt(lcf::DBArray<int32_t>::const_iterator& it);
  const std::string DecodeString(lcf::DBArray<int32_t>::const_iterator& it);
  bool isNumericOnly(const std::string& str);

private:
  MainWindow* m_parent;

  void log(const std::string& text) { m_lcfLogger.push_back(text); }

  // LCF
  LCF_Importer m_lcf;
  std::unique_ptr<lcf::rpg::Map> m_map;

  bool m_isOpen{false};
  bool m_navigate{false};
  bool m_attachToCommand{false};
  bool m_attachDummy{false};
  bool m_movementProcessing{false};
  bool m_jumpProcessing{false};

  bool m_unresolvedError{false};
  bool m_firstOpen{true};
  bool m_textParsing{false};

  // For Message Options
  bool m_windowTransparent{false};
  int m_windowPosition{2}; // 0 = up; 1 = middle; 2 = down (default)

  int m_selectedMapIndex = -1;
  int m_selectedEvent = -1;
  int m_selectedPage = -1;
  int m_selectedCommon = -1;
  int m_stringIndex{0};

  int m_convertMap{};
  int m_convertEventId{};
  int m_convertPage{};
  int m_commandIndex{};

  std::vector<std::string> m_lcfLogger;
  std::vector<std::string> m_commandLogger;
  std::vector<std::string> stringBuilder;

  std::optional<VariableSwitchPicker> m_picker;

  std::optional<CommonEventPicker> m_commonPicker;
  std::optional<StatePicker> m_statePicker;
  std::optional<ActorPicker> m_actorPicker;

  int m_commonIndex{};
  int m_stateIndex{};
  int m_actorIndex{};
  int m_variableIndex{};
  int m_switchIndex{};
};
