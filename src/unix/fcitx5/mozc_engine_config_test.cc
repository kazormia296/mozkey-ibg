// Copyright 2027 The Mozkey Authors
//
// Licensed under the Apache License, Version 2.0 (the "License");
// you may not use this file except in compliance with the License.
// You may obtain a copy of the License at
//
//     https://www.apache.org/licenses/LICENSE-2.0
//
// Unless required by applicable law or agreed to in writing, software
// distributed under the License is distributed on an "AS IS" BASIS,
// WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
// See the License for the specific language governing permissions and
// limitations under the License.

#include <fcitx-config/rawconfig.h>

#include <string>
#include <vector>

#include "testing/gunit.h"
#include "unix/fcitx5/mozc_engine.h"

namespace fcitx {
namespace {

// The options of the page as the configuration tools receive them: Fcitx
// sends the description over D-Bus in this order and the tools draw one row
// per option, top to bottom.
std::vector<std::string> OptionOrder(const RawConfig& description) {
  std::vector<std::string> order;
  const auto options = description.get("MozcEngineConfig");
  if (!options) {
    return order;
  }
  for (const auto& name : options->subItems()) {
    order.push_back(name);
  }
  return order;
}

TEST(MozcEngineConfigTest, SettingsWindowEntranceIsTheFirstRow) {
  MozcEngineConfig config;
  RawConfig description;
  config.dumpDescription(description);

  const std::vector<std::string> order = OptionOrder(description);
  ASSERT_FALSE(order.empty());
  // Live conversion, Zenz and the other conversion settings are reached only
  // through this group; as a button at the bottom of the page it was
  // overlooked.
  EXPECT_EQ(order.front(), "SettingsWindow");
}

TEST(MozcEngineConfigTest, SettingsWindowEntranceSaysWhatIsBehindIt) {
  MozcEngineConfig config;
  RawConfig description;
  config.dumpDescription(description);

  const auto group = description.get("MozcEngineConfig/SettingsWindow");
  ASSERT_TRUE(group);

  // The title of the group is the text that stands out on the page.
  const std::string* title = group->valueByPath("Description");
  ASSERT_NE(title, nullptr);
  EXPECT_NE(title->find("Zenz"), std::string::npos) << *title;

  // A nested configuration: the tools draw it as a titled box or a section.
  const std::string* group_type = group->valueByPath("Type");
  ASSERT_NE(group_type, nullptr);
  const auto entrance = description.get(*group_type + "/ConfigTool");
  ASSERT_TRUE(entrance) << *group_type;

  const std::string* type = entrance->valueByPath("Type");
  ASSERT_NE(type, nullptr);
  EXPECT_EQ(*type, "External");

  const std::string* command = entrance->valueByPath("External");
  ASSERT_NE(command, nullptr);
  EXPECT_TRUE(command->ends_with("mozc_tool --mode=config_dialog")) << *command;

  const std::string* label = entrance->valueByPath("Description");
  ASSERT_NE(label, nullptr);
  EXPECT_FALSE(label->empty());

  const std::string* tooltip = entrance->valueByPath("Tooltip");
  ASSERT_NE(tooltip, nullptr);
  EXPECT_FALSE(tooltip->empty());
}

TEST(MozcEngineConfigTest, SettingsWindowEntranceIsNotSaved) {
  MozcEngineConfig config;
  RawConfig saved;
  config.save(saved);

  // The group has no value; it must not leave a line in the user's file.
  EXPECT_FALSE(saved.get("SettingsWindow"));
  EXPECT_TRUE(saved.get("InitialMode"));

  // A file written without the group loads as before.
  MozcEngineConfig loaded;
  loaded.load(saved);
  EXPECT_EQ(loaded, config);
}

TEST(MozcEngineConfigTest, OtherToolsKeepTheirRows) {
  MozcEngineConfig config;
  RawConfig description;
  config.dumpDescription(description);

  for (const char* path :
       {"MozcEngineConfig/Dictionary Tool", "MozcEngineConfig/Add Word",
        "MozcEngineConfig/About Mozkey"}) {
    const auto option = description.get(path);
    ASSERT_TRUE(option) << path;
    const std::string* type = option->valueByPath("Type");
    ASSERT_NE(type, nullptr) << path;
    EXPECT_EQ(*type, "External") << path;
  }
}

}  // namespace
}  // namespace fcitx
