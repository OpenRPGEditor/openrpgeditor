#pragma once
#include "Database/EventCommands/EventDummy.hpp"
#include "Database/EventCommands/Loop.hpp"
#include "Database/EventCommands/RepeatAbove.hpp"
#include "Editor/Events/Commands/NoDialogCommand.hpp"

/**
 * Loop has nothing to set, but adds the loop's body and its Repeat Above with it.
 */
struct Dialog_Loop : NoDialogCommand<LoopCommand> {
  using NoDialogCommand::NoDialogCommand;

  std::vector<std::shared_ptr<IEventCommand>> getBatchCommands() override {
    std::vector<std::shared_ptr<IEventCommand>> eventCommands;
    eventCommands.push_back(getCommand());
    eventCommands.back()->setIndent(getParentIndent().value());
    eventCommands.push_back(std::make_shared<EventDummy>());
    eventCommands.back()->setIndent(getParentIndent().value() + 1);
    eventCommands.push_back(std::make_shared<RepeatAboveCommand>());
    eventCommands.back()->setIndent(getParentIndent().value());
    return eventCommands;
  }
};
