#pragma once

#include <filesystem>
#include <functional>
#include <string>
#include <string_view>
#include <vector>

namespace glacier {
class JsonLayout;
class LayoutEditor;
} // namespace glacier

namespace editor::LiveLayouts {
void track(glacier::JsonLayout& form, std::string_view name);
std::vector<std::filesystem::path> sources();
std::string edit(glacier::LayoutEditor& editor, const std::filesystem::path& source, std::function<void(std::string)> rejected = {});
std::string apply(glacier::LayoutEditor& editor);
void detach();
} // namespace editor::LiveLayouts
