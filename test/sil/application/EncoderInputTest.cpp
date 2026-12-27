#include "gmock/gmock.h"
#include "gtest/gtest.h"
#include "hal/Input.h"

#include <map>

namespace {
std::map<int, int> modes;
int buttonLevel = HIGH;
}

void pinMode(int pin, int mode) { modes[pin] = mode; }
int digitalRead(int pin) {
  EXPECT_EQ(pin, KEY_GPIO_ENCODER);
  return buttonLevel;
}

class EncoderInputTest : public testing::Test {
 protected:
  void SetUp() override {
    mockMillisEnabled = true;
    mockMillis = 0;
    modes.clear();
    buttonLevel = HIGH;
    state.reset();
  }
  void TearDown() override { mockMillisEnabled = false; }
  void sample(int level, unsigned long elapsed) {
    mockMillis += elapsed;
    buttonLevel = level;
    input.loop();
  }
  application::model::InputState state{};
  hal::Input input;
};

TEST_F(EncoderInputTest, OnlyEncoderPinsAreConfiguredAndAbsentKeysStayInactive) {
  input.begin(state);
  ASSERT_EQ(modes.size(), 3);
  EXPECT_EQ(modes.at(ENCODER_A_PIN), INPUT_PULLUP);
  EXPECT_EQ(modes.at(ENCODER_B_PIN), INPUT_PULLUP);
  EXPECT_EQ(modes.at(KEY_GPIO_ENCODER), INPUT_PULLUP);
  EXPECT_EQ(modes.count(4), 0);
  EXPECT_EQ(modes.count(5), 0);
  EXPECT_TRUE(state.getFunctionKeys().empty());
  EXPECT_TRUE(state.getTurnoutKeys().empty());
  sample(HIGH, 100);
  EXPECT_FALSE(state.isEncoderRisingEdge());
  EXPECT_FALSE(state.isShiftPressed());
  EXPECT_FALSE(state.isStopRisingEdge());
}

TEST_F(EncoderInputTest, BouncingPressGeneratesOneActionAndReleaseGeneratesNone) {
  input.begin(state);
  sample(LOW, 0);
  sample(HIGH, 5);
  sample(LOW, 5);
  sample(LOW, 24);
  EXPECT_FALSE(state.isEncoderRisingEdge());
  sample(LOW, 1);
  EXPECT_TRUE(state.isEncoderRisingEdge());
  sample(LOW, 200);
  EXPECT_FALSE(state.isEncoderRisingEdge());
  sample(HIGH, 0);
  sample(HIGH, 25);
  EXPECT_FALSE(state.isEncoderRisingEdge());
  sample(LOW, 0);
  sample(LOW, 25);
  EXPECT_TRUE(state.isEncoderRisingEdge());
}

TEST_F(EncoderInputTest, HeldButtonAtBootDoesNotTriggerDirectionChange) {
  buttonLevel = LOW;
  input.begin(state);
  sample(LOW, 100);
  EXPECT_FALSE(state.isEncoderRisingEdge());
}
