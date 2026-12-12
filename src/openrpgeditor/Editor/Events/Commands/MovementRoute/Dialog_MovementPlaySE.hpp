#pragma once
#include "Database/EventCommands/MovementRoute/PlaySE.hpp"
#include "Editor/Events/Commands/AudioCommandDialog.hpp"

using Dialog_MovementPlaySE = AudioCommandDialog<MovementPlaySECommand, AudioEditor::AudioType::SE, &MovementPlaySECommand::se>;
