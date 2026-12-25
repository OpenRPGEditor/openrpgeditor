# Check a plugin without starting OpenRPGEditor

Build the `ore_asbuild` target and run it from a terminal. Pass the AngelScript
source file that defines `void buildUi()`.

```sh
ore_asbuild --check src/main.as
ore_asbuild src/main.as
```

Both commands compile the script and reload the resulting bytecode in a fresh
AngelScript engine. Neither runs global initializers, callbacks or the panel.
A check therefore works without an open project, game or display. It catches
unknown functions and invalid entry point signatures. Try the plugin in the
editor to check layout data, file access and callbacks registered by name.

The compiler shares the editor's `ui`, `plugin`, `project` and `editor` bindings.
The bundled AngelScript `asbuild` sample informed the command-line workflow.
Host registration is built in, so you don't need an engine configuration file.

The second command writes `bin/main.plug`. For scripts outside `src`, the compiler
writes the `.plug` file beside the source. Pass a second path to choose another
destination. The input limit is 8 MiB. The
compiler reports errors on standard error and replaces the output only after
verification. Exit status 0 means success, 1 indicates a script or file error
and 2 indicates invalid arguments.

Keep the source with the plugin. Bytecode depends on the AngelScript version
and host API. Rebuild it when either changes. Verification only reads bytes
produced by the current invocation. The editor still opens the source script.
