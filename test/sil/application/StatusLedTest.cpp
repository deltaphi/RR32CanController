#include "gtest/gtest.h"

#include <Arduino.h>
#include "hal/StatusLed.h"

namespace {
int configuredPin;
int configuredMode;
int writtenPin;
int ledLevel;
int writeCount;
}  // namespace

void pinMode(int pin, int mode) {
  configuredPin = pin;
  configuredMode = mode;
}

void digitalWrite(int pin, int value) {
  writtenPin = pin;
  ledLevel = value;
  ++writeCount;
}

class StatusLedTest : public testing::Test {
 protected:
  void SetUp() override {
    configuredPin = writtenPin = -1;
    writeCount = 0;
    mockMillisEnabled = true;
    mockMillis = UINT32_MAX - 100U;
  }
  void TearDown() override { mockMillisEnabled = false; }
  hal::StatusLed led;
};

TEST_F(StatusLedTest, BlinkSurvivesClockWrapAndRepeatedModeSelection) {
  led.begin(2);
  EXPECT_EQ(configuredPin, 2);
  EXPECT_EQ(configuredMode, OUTPUT);
  EXPECT_EQ(ledLevel, LOW);
  led.setMode(hal::StatusLed::Mode::Blink);
  EXPECT_EQ(ledLevel, HIGH);
  mockMillis += 249U;
  led.setMode(hal::StatusLed::Mode::Blink);
  led.loop();
  EXPECT_EQ(ledLevel, HIGH);
  ++mockMillis;
  led.loop();
  EXPECT_EQ(ledLevel, LOW);
  mockMillis += 250U;
  led.loop();
  EXPECT_EQ(ledLevel, HIGH);
}

TEST_F(StatusLedTest, SteadyModesAndActiveLowPolarity) {
  led.begin(17, false);
  EXPECT_EQ(writtenPin, 17);
  EXPECT_EQ(ledLevel, HIGH);
  led.setMode(hal::StatusLed::Mode::On);
  EXPECT_EQ(ledLevel, LOW);
  mockMillis += 1000U;
  led.loop();
  EXPECT_EQ(ledLevel, LOW);
  led.setMode(hal::StatusLed::Mode::Blink, 100);
  mockMillis += 100U;
  led.loop();
  EXPECT_EQ(ledLevel, HIGH);
  led.setMode(hal::StatusLed::Mode::Off);
  mockMillis += 100U;
  led.loop();
  EXPECT_EQ(ledLevel, HIGH);
}

TEST_F(StatusLedTest, DelayedUpdatesPreservePhaseWithoutRapidCatchupWrites) {
  led.begin(2);
  led.setMode(hal::StatusLed::Mode::Blink, 100);
  const int initialWrites = writeCount;
  mockMillis += 450U;
  led.loop();
  EXPECT_EQ(ledLevel, HIGH);
  EXPECT_EQ(writeCount, initialWrites);
  mockMillis += 50U;
  led.loop();
  EXPECT_EQ(ledLevel, LOW);
  EXPECT_EQ(writeCount, initialWrites + 1);
}

TEST_F(StatusLedTest, DisabledPinDoesNotAccessGpio) {
  led.begin(-1);
  led.setMode(hal::StatusLed::Mode::On);
  led.setMode(hal::StatusLed::Mode::Blink);
  mockMillis += 250U;
  led.loop();
  EXPECT_EQ(configuredPin, -1);
  EXPECT_EQ(writeCount, 0);
}

TEST_F(StatusLedTest, ChangingBlinkIntervalRestartsPhase) {
  led.begin(2);
  led.setMode(hal::StatusLed::Mode::Blink, 100);
  mockMillis += 100U;
  led.loop();
  EXPECT_EQ(ledLevel, LOW);
  led.setMode(hal::StatusLed::Mode::Blink, 500);
  EXPECT_EQ(ledLevel, HIGH);
  mockMillis += 499U;
  led.loop();
  EXPECT_EQ(ledLevel, HIGH);
  ++mockMillis;
  led.loop();
  EXPECT_EQ(ledLevel, LOW);
}

TEST_F(StatusLedTest, ZeroBlinkIntervalUsesOneMillisecond) {
  led.begin(2);
  led.setMode(hal::StatusLed::Mode::Blink, 0);
  ++mockMillis;
  led.loop();
  EXPECT_EQ(ledLevel, LOW);
}
