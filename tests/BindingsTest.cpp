#include "Editor/Scripting/Bindings.hpp"
#include <memory>
#include <scriptstdstring/scriptstdstring.h>

namespace {
int twice(int n) {
  return n * 2;
}

struct Host {
  int value = 0;

  void set(int n) {
    value = n;
  }

  int get() const {
    return value;
  }

  void label(const std::string& s) {
    value += int(s.size());
  }
};
} // namespace

int main() {
  Host host;
  std::unique_ptr<asIScriptEngine, decltype([](auto* e) {
                    e->ShutDownAndRelease();
                  })>
      engine(asCreateScriptEngine());
  if (!engine) {
    return 1;
  }

  RegisterStdString(engine.get());
  ore::script::Bindings api(*engine);
  api.scope("tools").function("twice", twice).method("set", host, &Host::set).method("value", host, &Host::get).method("label", host, &Host::label);
  if (!api.valid() || std::string(engine->GetDefaultNamespace()) != "") {
    return 2;
  }

  auto* module = engine->GetModule("test", asGM_ALWAYS_CREATE);
  if (module->AddScriptSection("test", R"(void run(){tools::set(tools::twice(20)); tools::label("OK"); tools::set(tools::value());})") < 0 || module->Build() < 0) {
    return 3;
  }

  std::unique_ptr<asIScriptContext, decltype([](auto* c) {
                    c->Release();
                  })>
      context(engine->CreateContext());
  if (!context || context->Prepare(module->GetFunctionByDecl("void run()")) < 0 || context->Execute() != asEXECUTION_FINISHED || host.value != 42) {
    return 4;
  }

  api.scope("tools").function("twice", twice);
  return api.valid() || !api.error().contains("twice") ? 5 : 0;
}
