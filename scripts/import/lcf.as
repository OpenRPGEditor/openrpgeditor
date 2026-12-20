// Hooks run after their children. A command-specific hook takes precedence
// over convert_EventCommand or convert_MoveCommand. Unhandled data passes through.
int position = 2;
int background = 0;
string face;
int faceIndex = 0;

int p(uint i) { return lcf::param(i); }

int n(const string&in key) { return lcf::number(key); }

string q(const string&in text) { return lcf::quote(text); }

string flag(bool value) { return value ? "true" : "false"; }

int frames(int ticks) { return ticks > 0 ? ticks * 6 : 1; }

int character(int id) { return id == 10001 ? -1 : id == 10005 ? 0 : id; }

int direction(int d) { return d == 0 ? 8 : d == 1 ? 6 : d == 2 ? 2 : 4; }

string command(int code, const string&in args = "") { return '{"code":' + code + ',"indent":' + n("indent") + ',"parameters":[' + args + ']}'; }

void event(int code, const string&in args = "") { lcf::emit(command(code, args)); }

void convert_EventCommand() {
  // Preserve the original parameters when manual conversion is needed.
  event(108, q("LCF " + lcf::command() + " " + lcf::field("string") + " " + lcf::json("parameters")));
}

void convert_EventCommand_MessageOptions() {
  background = p(0) == 0 ? 0 : 2;
  position = p(1);
  lcf::emit("[]");
}

void convert_EventCommand_ChangeFaceGraphic() {
  face = lcf::field("string");
  faceIndex = p(0);
  lcf::emit("[]");
}

void convert_EventCommand_ShowMessage() {
  string header = q(face) + "," + faceIndex + "," + background + "," + position;
  lcf::emit("[" + command(101, header) + "," + command(401, q(lcf::field("string"))) + "]");
}

void convert_EventCommand_ShowMessage_2() { event(401, q(lcf::field("string"))); }

void convert_EventCommand_Comment() { event(108, q(lcf::field("string"))); }

void convert_EventCommand_Comment_2() { event(408, q(lcf::field("string"))); }

void convert_EventCommand_ControlSwitches() {
  if (p(3) > 1) {
    convert_EventCommand();
    return;
  }
  event(121, "" + p(1) + "," + p(2) + "," + p(3));
}

void convert_EventCommand_ControlVars() {
  if (p(4) > 2) {
    convert_EventCommand();
    return;
  }
  string args = "" + p(1) + "," + p(2) + "," + p(3) + "," + p(4) + "," + p(5);
  if (p(4) == 2)
    args += "," + p(6);
  event(122, args);
}

void convert_EventCommand_ChangeGold() { event(125, "" + p(0) + "," + p(1) + "," + p(2)); }

void convert_EventCommand_ChangeItems() { event(126, "" + p(2) + "," + p(0) + "," + p(3) + "," + p(4)); }

string actor() { return (p(0) == 2 ? "1," : "0,") + (p(0) == 0 ? 0 : p(1)); }

string quantity() { return actor() + "," + p(2) + "," + p(3) + "," + p(4); }

void convert_EventCommand_ChangeExp() { event(315, quantity() + "," + flag(p(5) != 0)); }

void convert_EventCommand_ChangeHP() { event(311, quantity() + "," + flag(p(5) != 0)); }

void convert_EventCommand_ChangeSP() { event(312, quantity()); }

void convert_EventCommand_ChangeCondition() { event(313, actor() + "," + p(2) + "," + p(3)); }

void convert_EventCommand_FullHeal() { event(314, actor()); }

void convert_EventCommand_Teleport() { event(201, "0," + p(0) + "," + p(1) + "," + p(2) + ",0,0"); }

void convert_EventCommand_ChangeEventLocation() { event(203, "" + character(p(0)) + "," + p(1) + "," + p(2) + "," + p(3) + ",0"); }

void convert_EventCommand_TradeEventLocations() { event(203, "" + character(p(0)) + ",2," + character(p(1)) + ",0,0"); }

void convert_EventCommand_ErasePicture() { event(235, "" + p(0)); }

void convert_EventCommand_ShowBattleAnimation() { event(212, "" + character(p(1)) + "," + p(0) + "," + flag(p(2) != 0)); }

void convert_EventCommand_PlayerVisibility() { event(211, "" + p(0)); }

void convert_EventCommand_TintScreen() {
  int gray = p(3) > 100 ? 0 : 255 - p(3) * 255 / 100;
  event(223, "[" + (p(0) * 255 / 100 - 255) + "," + (p(1) * 255 / 100 - 255) + "," + (p(2) * 255 / 100 - 255) + "," + gray + "]," + frames(p(4)) + "," + flag(p(5) != 0));
}

void convert_EventCommand_FlashScreen() {
  event(224, "[" + (p(0) * 255 / 31) + "," + (p(1) * 255 / 31) + "," + (p(2) * 255 / 31) + "," + (p(3) * 255 / 31) + "]," + frames(p(4)) + "," + flag(p(5) != 0));
}

void convert_EventCommand_ShakeScreen() { event(225, "" + p(0) + "," + p(1) + "," + frames(p(2)) + "," + flag(p(3) != 0)); }

void convert_EventCommand_Wait() { event(230, "" + frames(p(0))); }

void convert_EventCommand_Label() { event(118, q("" + p(0))); }

void convert_EventCommand_JumpToLabel() { event(119, q("" + p(0))); }

void convert_EventCommand_CallCommonEvent() { event(117, "" + p(0)); }

void convert_EventCommand_ChangeSaveAccess() { event(134, "" + p(0)); }

void convert_EventCommand_ChangeMainMenuAccess() { event(135, "" + p(0)); }

string audio(int volume, int pitch) { return '{"name":' + q(lcf::field("string")) + ',"volume":' + volume + ',"pitch":' + pitch + ',"pan":0}'; }

void convert_EventCommand_PlayBGM() { event(241, audio(p(0), p(1))); }

void convert_EventCommand_PlaySound() { event(250, audio(p(0), p(1))); }

void convert_EventCommand_FadeOutBGM() { event(242, "" + (p(0) == 0 ? 1 : p(0) / 1000)); }

void convert_MoveCommand() {
  int id = n("command_id");
  int code = 45;
  string args;
  if (id < 4)
    code = id == 0 ? 4 : id == 1 ? 3 : id == 2 ? 1 : 2;
  else if (id < 8)
    code = id == 4 ? 8 : id == 5 ? 6 : id == 6 ? 5 : 7;
  else if (id <= 11)
    code = id + 1;
  else if (id < 16)
    code = id == 12 ? 19 : id == 13 ? 18 : id == 14 ? 16 : 17;
  else if (id <= 22)
    code = id + 4;
  else if (id == 23) {
    code = 15;
    args = "15";
  } else if (id == 26 || id == 27)
    code = id + 9;
  else if (id == 32 || id == 33) {
    code = id - 5;
    args = "" + n("parameter_a");
  } else if (id == 34) {
    code = 41;
    args = q(lcf::field("parameter_string")) + "," + n("parameter_a");
  } else if (id == 35) {
    code = 44;
    args = '{"name":' + q(lcf::field("parameter_string")) + ',"volume":' + n("parameter_a") + ',"pitch":' + n("parameter_b") + ',"pan":0}';
  } else if (id == 36 || id == 37)
    code = id + 1;
  else if (id == 38 || id == 39)
    code = id == 38 ? 32 : 31;
  else
    args = q("// LCF " + lcf::command());
  lcf::emit('{"code":' + code + ',"parameters":[' + args + ']}');
}

void convert_MoveRoute() {
  string list = lcf::json("move_commands");
  list = list.substr(0, list.length() - 1) + (list == "[]" ? "" : ",") + '{"code":0,"parameters":[]}]';
  lcf::emit('{"repeat":' + flag(n("repeat") != 0) + ',"skippable":' + flag(n("skippable") != 0) + ',"wait":false,"list":' + list + '}');
}

void convert_EventPageCondition_Flags() {
  lcf::emit('{"switch1Valid":' + flag(n("switch_a") != 0) + ',"switch2Valid":' + flag(n("switch_b") != 0) + ',"variableValid":' + flag(n("variable") != 0) + ',"itemValid":' + flag(n("item") != 0) +
            ',"actorValid":' + flag(n("actor") != 0) + '}');
}

void convert_EventPageCondition() {
  string flags = lcf::json("flags");
  lcf::emit(flags.substr(0, flags.length() - 1) + ',"switch1Id":' + n("switch_a_id") + ',"switch2Id":' + n("switch_b_id") + ',"variableId":' + n("variable_id") + ',"variableValue":' +
            n("variable_value") + ',"itemId":' + n("item_id") + ',"actorId":' + n("actor_id") + ',"selfSwitchValid":false,"selfSwitchCh":"A"}');
}

void convert_EventPage() {
  int movement = n("move_type");
  int animation = n("animation_type");
  int frequency = n("move_frequency");
  string image = '{"characterName":' + q(lcf::field("character_name")) + ',"characterIndex":' + n("character_index") + ',"direction":' + direction(n("character_direction")) + ',"pattern":' +
                 n("character_pattern") + ',"tileId":0}';
  lcf::emit('{"image":' + image + ',"trigger":' + n("trigger") + ',"moveType":' +
            (movement < 2    ? movement
             : movement == 4 ? 2
                             : 3) +
            ',"moveSpeed":' + n("move_speed") + ',"moveFrequency":' + (frequency > 5 ? 5 : frequency) + ',"priorityType":' + n("layer") + ',"moveRoute":' + lcf::json("move_route") + ',"walkAnime":' +
            flag(animation < 2) + ',"stepAnime":' + flag(animation == 1 || animation == 3) + ',"directionFix":' + flag(animation >= 2) + ',"through":false,"conditions":' + lcf::json("condition") +
            ',"list":' + lcf::json("event_commands") + '}');
  position = 2;
  background = 0;
  face = "";
  faceIndex = 0;
}

void convert_EventCommand_END() { event(0); }

void convert_EventCommand_EndLoop() { event(413); }

void convert_EventCommand_Loop() { event(112); }

void convert_EventCommand_BreakLoop() { event(113); }

void convert_EventCommand_OpenLoadMenu() { event(351); }

void convert_EventCommand_EnterExitVehicle() { event(206); }

void convert_EventCommand_EraseScreen() { event(221); }

void convert_EventCommand_ShowScreen() { event(222); }

void convert_EventCommand_MemorizeBGM() { event(243); }

void convert_EventCommand_PlayMemorizedBGM() { event(244); }

void convert_EventCommand_OpenSaveMenu() { event(352); }

void convert_EventCommand_OpenMainMenu() { event(351); }

void convert_EventCommand_EndEventProcessing() { event(115); }

void convert_EventCommand_EraseEvent() { event(214); }

void convert_EventCommand_GameOver() { event(353); }

void convert_EventCommand_ReturntoTitleScreen() { event(354); }

void convert_EventCommand_ShowChoiceEnd() { event(404); }

void convert_EventCommand_EndShop() { event(0); }

void convert_EventCommand_ElseBranch() { event(411); }

void convert_EventCommand_EndBranch() { event(412); }
