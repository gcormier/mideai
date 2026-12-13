// Which capability offers each button.

#include <gtest/gtest.h>

#include "esphome/components/mideai_buttons/mideai_button.h"

namespace esphome::mideai_buttons::testing {

using mideai_protocol::Capabilities;

// Self clean is offered by capability 0x0039, nothing else.
TEST(ButtonSupportedTest, SelfClean) {
  Capabilities capabilities;
  EXPECT_FALSE(button_supported(ButtonType::BUTTON_TYPE_SELF_CLEAN, capabilities));
  capabilities.filter_notice = true;
  EXPECT_FALSE(button_supported(ButtonType::BUTTON_TYPE_SELF_CLEAN, capabilities));
  capabilities.self_clean = true;
  EXPECT_TRUE(button_supported(ButtonType::BUTTON_TYPE_SELF_CLEAN, capabilities));
}

// The filter reset is offered by a filter reminder (capability 0x0217 as 1, 2 or 4), nothing else.
TEST(ButtonSupportedTest, FilterReset) {
  Capabilities capabilities;
  EXPECT_FALSE(button_supported(ButtonType::BUTTON_TYPE_FILTER_RESET, capabilities));
  capabilities.self_clean = true;
  capabilities.filter_clean = true;
  EXPECT_FALSE(button_supported(ButtonType::BUTTON_TYPE_FILTER_RESET, capabilities));
  capabilities.filter_notice = true;
  EXPECT_TRUE(button_supported(ButtonType::BUTTON_TYPE_FILTER_RESET, capabilities));
}

// No type is no button.
TEST(ButtonSupportedTest, Count) {
  Capabilities capabilities;
  capabilities.self_clean = true;
  capabilities.filter_notice = true;
  EXPECT_FALSE(button_supported(ButtonType::BUTTON_TYPE_COUNT, capabilities));
}

}  // namespace esphome::mideai_buttons::testing
