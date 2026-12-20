# OpenRPGEditor on GlacierUI

Check out GlacierUI beside OpenRPGEditor. The port uses the [GlacierUI foundation](https://github.com/Antidote/glacierui/pull/1).
Install its build dependencies, nlohmann_json and spdlog. From the OpenRPGEditor root run

```sh
cmake -S . -B build -G Ninja
cmake --build build
ctest --test-dir build
build/OpenRPGEditor /path/to/Game.rpgproject
```

You can also pass a Game.rmmzproject file or the project directory.
Set `GLACIER_SOURCE_DIR` to use another checkout.

Select a map, move an event or paint regions. Save writes the active map.
In the Database tab, Save writes Tilesets.json. Reload discards changes to
the active document. Use a copy of your project while the port is underway.
