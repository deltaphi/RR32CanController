#include "gmock/gmock.h"
#include "gtest/gtest.h"

#include "RR32Can/RR32Can.h"

#include "MocksAndFixtures.h"

TEST_F(MainFixture, IdleScreen) {
  EXPECT_FALSE(masterControl.getDisplayModel().isCursorEnabled());
  EXPECT_STREQ(masterControl.getDisplayModel().getWritableBuffer(0), "No Engine");
  EXPECT_STREQ(masterControl.getDisplayModel().getWritableBuffer(1), "RR32Can");
}

class TurnoutMenuTest : public ::testing::Test {
 protected:
  void SetUp() override {
    ON_CALL(input.encoder, setPosition(::testing::_)).WillByDefault([this](long value) {
      position = value;
    });
    ON_CALL(input.encoder, getPosition()).WillByDefault([this]() { return position; });
    input.reset();
    for (auto& key : input.getTurnoutKeys()) {
      key.forceDebounce(LOW);
      key.getAndResetEdgeFlag();
    }
    map.begin();
    menu.begin(storage);
    menu.loadCurrentKey(input, map, lists);
  }

  void tick() {
    menu.loop(input, master, map, lists);
    menu.updateDisplay(display, map);
  }

  void toggleMode() {
    input.getFunctionKeys()[0].forceDebounce(LOW);
    input.getFunctionKeys()[0].getAndResetEdgeFlag();
    input.getFunctionKeys()[0].forceDebounce(HIGH);
    tick();
  }

  void commit() {
    input.getEncoderKey().forceDebounce(HIGH);
    input.getEncoderKey().getAndResetEdgeFlag();
    input.getEncoderKey().forceDebounce(LOW);
    tick();
  }

  long position = 0;
  application::model::InputState input{};
  application::model::TurnoutMap map;
  application::model::ActionListModel::DB_t lists;
  application::model::DisplayModel display;
  application::controller::TurnoutMenu menu;
  application::controller::MasterControl master;
  testing::NiceMock<TurnoutMapStorageCbkMock> storage;
};

TEST_F(TurnoutMenuTest, EmptyActionListsCannotBeCommittedAndCanBeExited) {
  const auto original = map.lookupTurnout(0);
  toggleMode();
  EXPECT_STREQ(display.getWritableBuffer(1), "No action lists");
  position = 42;
  tick();
  EXPECT_EQ(position, 1);
  commit();
  EXPECT_EQ(map.lookupTurnout(0).mode, original.mode);
  EXPECT_EQ(map.lookupTurnout(0).address.value(), original.address.value());
  toggleMode();
  position = 7;
  tick();
  commit();
  EXPECT_EQ(RR32Can::HumanTurnoutAddress(map.lookupTurnout(0).address).value(), 7);
}

TEST_F(TurnoutMenuTest, ModeChangeClampsAddressAndShowsSelectedDirection) {
  position = 100;
  tick();
  lists.resize(2);
  toggleMode();
  EXPECT_EQ(position, 2);
  commit();
  EXPECT_EQ(map.lookupTurnout(0).mode, application::model::TurnoutAddressMode::MultiTurnout);
  EXPECT_EQ(RR32Can::HumanTurnoutAddress(map.lookupTurnout(0).address).value(), 2);
  EXPECT_STREQ(display.getWritableBuffer(0), "Button: 0 (G)");
  input.getTurnoutKeys()[1].forceDebounce(HIGH);
  tick();
  EXPECT_STREQ(display.getWritableBuffer(0), "Button: 1 (R)");
}
