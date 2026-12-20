#include <Effekseer.h>

#include <filesystem>

int main(int argc, char** argv) {
  const auto manager = Effekseer::Manager::Create(1024);
  if (!manager)
    return 1;
  for (int i = 1; i < argc; ++i) {
    const auto path = std::filesystem::path(argv[i]).u16string();
    const auto effect = Effekseer::Effect::Create(manager, path.c_str());
    if (!effect)
      return 2;
    const auto handle = manager->Play(effect, 0, 0, 0);
    if (handle < 0)
      return 3;
    manager->Update();
    manager->StopEffect(handle);
    manager->Update();
  }
  return 0;
}
