#pragma once
#include "Editor/Scripting/Bindings.hpp"

namespace ore::script {
struct EditorBindings {
  template <class Host>
  static void bind(Bindings& api, Host& host) {
    api.scope("editor").method("mapName", host, &Host::mapName).method("width", host, &Host::width).method("height", host, &Host::height);
  }
};
} // namespace ore::script
