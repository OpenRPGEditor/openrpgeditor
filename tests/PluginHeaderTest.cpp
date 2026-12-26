#include "Database/PluginHeader.hpp"

#include <string>
#include <string_view>
#include <vector>

namespace {
bool deployment() {
  const auto header = PluginHeader::parse(R"(/*:
 * @plugindesc Map preview
 * @author Studio
 * @requiredAssets img/maps/Summer dusk
 * @requiredAssets audio/bgm/Sea
 * @param Image
 * @type file
 * @dir img/maps/
 * @require 1
 * @noteParam scenery
 * @noteRequire 1
 * @noteDir img/parallaxes/
 * @noteType file
 * @noteData maps
 * @noteParam icon
 * @noteDir img/pictures/
 * @noteType file
 * @noteData items
 */)");
  if (header.requiredAssets != std::vector<std::string>{"img/maps/Summer dusk", "audio/bgm/Sea"} || header.noteParameters.size() != 2 || header.parameters.size() != 1 ||
      !header.parameters.front().require || header.parameters.front().dir != "img/maps/") {
    return false;
  }

  const auto& first = header.noteParameters.front();
  const auto& last = header.noteParameters.back();
  return first.name == "scenery" && first.dir == "img/parallaxes/" && first.require && first.data == "maps" && first.type == "file" && last.name == "icon" && !last.require && last.data == "items" &&
         last.dir == "img/pictures/";
}

bool commands() {
  const auto header = PluginHeader::parse(R"(/*:
 * @target MZ
 * @plugindesc Weather
 * @author Studio
 * @url https://example.org/weather
 * @base Core
 * @base Climate
 * @orderAfter Clock
 * @orderBefore Lighting
 * @help----
 * Select weather.
    Changes the current map.
 * @param Root
 * @param Enabled
 * @text Run
 * @parent Root
 * @type boolean
 * @on Yes
 * @off No
 * @default true
 * @command change
 * @text Change weather
 * @desc Duration in ticks.
 * @arg frames
 * @type number
 * @min -2.5
 * @max 120
 * @decimals 1
 * @default 20
 * @arg options
 * @type struct<Weather>[]
 * @command clear
 * @arg mode
 * @type select
 * @option Sun
 * @value bright
 * @option Fog
 */
/*~struct~Weather:
 * @param Image
 * @type file
 * @dir img/weather/
 */
/*~struct~Weather:ja
 * @param Image
 * @text 画像
 * @type file
 * @dir img/weather/
 */)",
                                          "ja_JP");
  if (header.target != "MZ" || header.description != "Weather" || header.author != "Studio" || header.url != "https://example.org/weather" ||
      header.basePlugins != std::vector<std::string>{"Core", "Climate"} || header.orderAfter != std::vector<std::string>{"Clock"} || header.orderBefore != std::vector<std::string>{"Lighting"} ||
      !header.help.starts_with("----\nSelect weather.\n    Changes the current map.") || header.parameters.size() != 2 || header.commands.size() != 2 || !header.structs.contains("Weather")) {
    return false;
  }

  const auto& enabled = header.parameters.back();
  const auto* change = header.command("change");
  const auto* clear = header.command("clear");
  if (enabled.name != "Enabled" || enabled.parent != "Root" || enabled.displayName() != "Run" || enabled.on != "Yes" || enabled.off != "No" || enabled.defaultValue != "true" || change == nullptr ||
      change->displayName() != "Change weather" || change->description != "Duration in ticks." || change->arguments.size() != 2 || clear == nullptr || clear->arguments.size() != 1) {
    return false;
  }

  const auto& frames = change->arguments.front();
  const auto& options = change->arguments.back();
  const auto& choices = clear->arguments.front().options;
  const auto& fields = header.structs.at("Weather");
  return frames.min == -2.5 && frames.max == 120 && frames.decimals == 1 && frames.defaultValue == "20" && options.isList() && options.structName() == "Weather" && fields.size() == 1 &&
         fields.front().displayName() == "画像" && choices.size() == 2 && choices.front().second == "bright" && choices.back().second == "Fog";
}

bool locales() {
  constexpr std::string_view source = R"(/*:
 * @plugindesc Default
 */
/*:zh
 * @plugindesc 中文
 */
/*:zh-TW
 * @plugindesc 繁體
 */)";
  return PluginHeader::parse(source, "zh_TW").description == "繁體" && PluginHeader::parse(source, "zh_CN").description == "中文" && PluginHeader::parse(source, "zho").description == "Default" &&
         PluginHeader::parse(source, "fr").description == "Default";
}

bool numericLimits() {
  const auto header = PluginHeader::parse("/*:\r\n * @param Duration\r\n * @min -3abc\r\n * @max nan\r\n * @decimals 1e100\r\n */");
  return header.parameters.size() == 1 && !header.parameters.front().min && !header.parameters.front().max && header.parameters.front().decimals == 0;
}
} // namespace

int main() {
  if (!deployment()) {
    return 1;
  }

  if (!commands()) {
    return 2;
  }

  if (!locales()) {
    return 3;
  }

  return numericLimits() ? 0 : 4;
}
