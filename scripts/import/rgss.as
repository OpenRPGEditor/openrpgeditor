// The same hooks handle XP, VX and Ace. rgss::engine() selects a dialect.
// Override a single command with a function such as convert_EventCommand_230.
void convert_EventCommand() {
  rgss::emit('{"code":' + rgss::number("code") + ',"indent":' + rgss::number("indent") + ',"parameters":' + rgss::json("parameters") + '}');
}

void convert_MoveCommand() {
  rgss::emit('{"code":' + rgss::number("code") + ',"parameters":' + rgss::json("parameters") + '}');
}

void convert_Table() { rgss::emit(rgss::json("cells")); }
void convert_Color() { rgss::emit(rgss::json("channels")); }
void convert_Tone() { rgss::emit(rgss::json("channels")); }
