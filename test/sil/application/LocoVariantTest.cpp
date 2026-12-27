#include "RR32Can/RR32Can.h"
#include "MocksAndFixtures.h"
#include "application/controller/SerialLocoList.h"
#include "RR32Can/util/constexpr.h"
#include "RR32CanEngineDb/util/Crc.h"

#include <string>
#include <vector>

namespace {
void feed(const std::string& text, bool corrupt = false) {
  RR32Can::Crc crc;
  crc.reset();
  for (auto c : text) crc.updateCrc(static_cast<uint8_t>(c));
  RR32Can::RR32Can.HandlePacket(
      RR32Can::util::Config_Data_Stream(text.size(), crc.getCrc() ^ (corrupt ? 1 : 0)));
  for (size_t i = 0; i < text.size(); i += 8) {
    char data[9]{};
    text.copy(data, 8, i);
    RR32Can::RR32Can.HandlePacket(RR32Can::util::Config_Data_Stream(data));
  }
}

std::vector<std::pair<uint32_t, std::string>> names;
bool acceptOutput = true;
bool collect(uint32_t index, const char* name) {
  names.emplace_back(index, name);
  return acceptOutput;
}
}  // namespace

class LocoVariantTest : public testing::Test {
 protected:
  void SetUp() override {
    mockMillisEnabled = true;
    mockMillis = 100;
    names.clear();
    acceptOutput = true;
    ON_CALL(master.getInputState().encoder, setPosition(testing::_))
        .WillByDefault([this](long value) { position = value; });
    ON_CALL(master.getInputState().encoder, getPosition())
        .WillByDefault([this]() { return position; });
    master.begin(settings, turnouts, actions);
    RR32Can::Station::CallbackStruct callbacks;
    callbacks.tx = &tx;
    callbacks.engine = &master;
    callbacks.system = &master;
    RR32Can::RR32Can.begin(0, callbacks);
    ON_CALL(tx, SendPacket(testing::_)).WillByDefault(
        [this](const RR32Can::CanFrame& frame) { sent.push_back(frame); });
  }
  void TearDown() override {
    RR32Can::RR32Can.AbortCurrentConfigRequest();
    mockMillisEnabled = false;
  }
  void select() {
    ASSERT_TRUE(master.selectLocomotive("Test engine"));
    feed("[lokomotive]\n.uid=0x1234\n.adresse=0x12\n.typ=dcc\n");
    master.loop();
  }
  void synchronize() {
    master.setLocoVelocity(0x1234, 321);
    master.setLocoDirection(0x1234, RR32Can::EngineDirection::FORWARD);
    master.loop();
  }
  long position = 0;
  testing::NiceMock<SettingsStorageCbkMock> settings;
  testing::NiceMock<TurnoutMapStorageCbkMock> turnouts;
  testing::NiceMock<ActionlistStorageCbkMock> actions;
  testing::NiceMock<StationTxCbkMock> tx;
  application::controller::MasterControl master;
  application::controller::SerialLocoList list;
  std::vector<RR32Can::CanFrame> sent;
};

TEST_F(LocoVariantTest, SelectionWaitsForBothStateRepliesAndDiscardsOldRotation) {
  select();
  ASSERT_EQ(master.activeLocomotive(), nullptr);
  position = 900;
  master.loop();
  master.setLocoVelocity(0x9999, 111);  // Another engine cannot synchronize ours.
  master.setLocoDirection(0x1234, RR32Can::EngineDirection::FORWARD);
  master.loop();
  ASSERT_EQ(master.activeLocomotive(), nullptr);
  master.setLocoVelocity(0x1234, 321);
  master.loop();
  ASSERT_NE(master.activeLocomotive(), nullptr);
  EXPECT_EQ(position, 321);
  EXPECT_EQ(master.getInputState().lastEncoderState.position, 321);
  master.setLocoVelocity(0x1234, 456);
  EXPECT_EQ(position, 456);
  EXPECT_EQ(master.getInputState().lastEncoderState.position, 456);
}

TEST_F(LocoVariantTest, TimeoutLeavesIdleAndAllowsRetry) {
  ASSERT_TRUE(master.selectLocomotive("Missing"));
  EXPECT_FALSE(master.selectLocomotive("Other"));
  mockMillis += 15000;
  master.loop();
  EXPECT_EQ(master.getUIMode(), application::controller::MasterControl::UIMode::IDLE);
  EXPECT_EQ(master.activeLocomotive(), nullptr);
  EXPECT_TRUE(master.selectLocomotive("Retry"));
}

TEST_F(LocoVariantTest, MissingStateFeedbackTimesOutWithoutEnablingControl) {
  select();
  master.setLocoVelocity(0x1234, 321);
  mockMillis += 15000;
  master.loop();
  EXPECT_EQ(master.getUIMode(), application::controller::MasterControl::UIMode::IDLE);
  EXPECT_EQ(master.activeLocomotive(), nullptr);
}

TEST_F(LocoVariantTest, PressDuringSynchronizationIsDiscarded) {
  select();
  auto& button = master.getInputState().getEncoderKey();
  button.forceDebounce(HIGH);
  button.getAndResetEdgeFlag();
  button.forceDebounce(LOW);
  sent.clear();
  synchronize();
  ASSERT_NE(master.activeLocomotive(), nullptr);
  for (const auto& frame : sent) {
    EXPECT_NE(frame.id.getCommand(), RR32Can::Command::SYSTEM_COMMAND);
    if (frame.id.getCommand() == RR32Can::Command::LOCO_DIRECTION) {
      EXPECT_EQ(frame.data.dlc, 4);  // State request, not a direction command.
    }
  }
}

TEST_F(LocoVariantTest, MissingAndCorruptLocomotiveDataNeverBecomeActive) {
  ASSERT_TRUE(master.selectLocomotive("Missing"));
  feed("[ERROR]\n.reason=unknown\n");
  master.loop();
  EXPECT_EQ(master.getUIMode(), application::controller::MasterControl::UIMode::IDLE);
  ASSERT_TRUE(master.selectLocomotive("Corrupt"));
  feed("[lokomotive]\n.uid=0x1234\n", true);
  master.loop();
  EXPECT_EQ(master.getUIMode(), application::controller::MasterControl::UIMode::IDLE);
  EXPECT_EQ(master.activeLocomotive(), nullptr);
}

TEST_F(LocoVariantTest, PushbuttonStopsThenReversesWithoutSpeedCommand) {
  select();
  synchronize();
  ASSERT_NE(master.activeLocomotive(), nullptr);
  sent.clear();
  auto& button = master.getInputState().getEncoderKey();
  button.forceDebounce(HIGH);
  button.getAndResetEdgeFlag();
  button.forceDebounce(LOW);
  master.loop();
  ASSERT_EQ(sent.size(), 2);
  EXPECT_EQ(sent[0].id.getCommand(), RR32Can::Command::SYSTEM_COMMAND);
  EXPECT_EQ(sent[1].id.getCommand(), RR32Can::Command::LOCO_DIRECTION);
  EXPECT_EQ(position, 0);
}

TEST_F(LocoVariantTest, ListStreamsMoreThan256SparseEntriesAndPreservesSelection) {
  select();
  synchronize();
  master.setExternalConfigBusy(true);
  list.begin(collect);
  EXPECT_FALSE(master.selectLocomotive("Other"));
  std::string text = "[lokliste]\n";
  for (unsigned i = 0; i < 300; ++i) {
    text += ".idx=" + std::to_string(i * 1000) + "\n.name=Engine " + std::to_string(i) + "\n";
  }
  feed(text);
  list.loop();
  EXPECT_FALSE(list.busy());
  EXPECT_TRUE(list.succeeded());
  ASSERT_EQ(names.size(), 300);
  EXPECT_EQ(names.back().first, 299000);
  EXPECT_EQ(names.back().second, "Engine 299");
  ASSERT_NE(master.activeLocomotive(), nullptr);
  EXPECT_STREQ(master.activeLocomotive()->getName(), "Test engine");
}

TEST_F(LocoVariantTest, EmptyListAndLastEntryCompleteCorrectly) {
  list.begin(collect);
  feed("[lokliste]\n");
  list.loop();
  EXPECT_TRUE(list.succeeded());
  EXPECT_EQ(list.count(), 0);
  list.begin(collect);
  feed("[lokliste]\n.idx=99\n.name=Only engine\n");
  list.loop();
  EXPECT_TRUE(list.succeeded());
  ASSERT_EQ(names.size(), 1);
  EXPECT_EQ(names[0].second, "Only engine");
}

TEST_F(LocoVariantTest, ListErrorsAndOutputOverflowReportIncomplete) {
  list.begin(collect);
  feed("[lokliste]\n.idx=1\n.name=Engine\n", true);
  list.loop();
  EXPECT_FALSE(list.succeeded());
  list.begin(collect);
  feed("[ERROR]\n.reason=unknown\n");
  list.loop();
  EXPECT_FALSE(list.succeeded());
  list.begin(collect);
  mockMillis += 15000;
  list.loop();
  EXPECT_FALSE(list.busy());
  EXPECT_FALSE(list.succeeded());
  list.begin(collect);
  acceptOutput = false;
  feed("[lokliste]\n.idx=1\n.name=Engine\n");
  list.loop();
  EXPECT_FALSE(list.succeeded());
}
