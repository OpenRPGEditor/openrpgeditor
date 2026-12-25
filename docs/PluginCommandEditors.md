# Editing plugin commands

Register the commands your AngelScript plugin handles in `buildUi()`. A plugin
can register editors without creating a panel. This example edits the tail of
an MV command such as `Wind north 3` and a named argument of an MZ command.

```angelscript
void buildUi() {
  ui::registerMvCommand("Wind", "windForm", "saveWind");
  ui::registerMzCommand("Weather", "setWind", "weatherForm", "saveWeather");
}

void windForm() {
  ui::lineEdit("tail", ui::argument(""));
}

bool saveWind() {
  return ui::setArgument("", ui::value("tail"));
}

void weatherForm() {
  ui::lineEdit("direction", ui::argument("direction"));
}

bool saveWeather() {
  string direction = ui::value("direction");
  return direction != "" && ui::setArgument("direction", direction);
}
```

MV matches the first token exactly, including case. The empty argument key
reads everything after the first separator, preserving additional spaces. MZ
matches both the engine plugin ID and command ID. Its argument keys are the
internal names from the plugin header. A missing key reads as an empty string.
Writes can add strings and update existing strings. Other values are preserved.

Each form starts with fresh script globals and the same host bindings as the
loaded plugin. The named builder runs once and can use `ui::load` or native
controls. The usual `onUiEvent` callback handles interaction. Only the named
save callback can write arguments. Returning false discards the proposed
writes and allows another attempt. Cancel closes the form without applying it.

In C++, call `plugin.openCommandEditor(command, form)` with a separate
`PluginUi`. Use the built-in editor if this returns false. On acceptance call
`form.applyCommandEditor(draft)` and commit only on success. Keep the host
objects captured by the binding callback alive for both widgets. Registrations
belong to the loaded plugin. Each script callback has a 250 ms deadline.
