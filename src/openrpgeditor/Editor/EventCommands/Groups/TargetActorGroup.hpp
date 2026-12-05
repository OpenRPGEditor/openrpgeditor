#pragma once

#include "Editor/CommonUI/ObjectPicker.hpp"
#include "Editor/CommonUI/VariableSwitchPicker.hpp"

#include <optional>

/**
 * The Actor group of the event command dialogs, a fixed actor (or the entire party) or the actor whose ID is in a
 * variable. Modelled on the MV editor's Group_TargetActor.
 */
class TargetActorGroup {
public:
  enum class Type {
    Fixed,
    Variable,
  };

  void setup(Type type, int value);
  /**
   * Shorthand for the commands that store the type as their own enum, which all share this order.
   */
  template <typename T>
  void setup(T type, const int value) {
    setup(static_cast<Type>(type), value);
  }

  /**
   * The Type as an int, like the commands store it.
   */
  [[nodiscard]] int type() const { return m_type; }
  /**
   * The actor's ID, 0 for the entire party, or the variable's ID.
   */
  [[nodiscard]] int value() const { return m_type == static_cast<int>(Type::Fixed) ? m_actor : m_variable; }

  void draw();

private:
  int m_type{0};
  int m_actor{0};
  int m_variable{1};
  std::optional<ActorPicker> m_actorPicker;
  std::optional<VariableSwitchPicker> m_variablePicker;
};
