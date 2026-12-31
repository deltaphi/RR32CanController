#include "RR32Can/RR32Can.h"

#include "MocksAndFixtures.h"
#include "RR32Can/util/constexpr.h"
#include "RR32CanEngineDb/util/Crc.h"
#include "application/ConsoleApplications/loco.h"
#include "application/controller/SerialBridge.h"

#include <cstring>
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

std::string nameOf(int number) { return "Engine " + std::to_string(number); }

void feedDraining(const std::string& text, application::controller::SerialBridge& bridge,
                  std::vector<std::string>& replies) {
  RR32Can::Crc crc;
  crc.reset();
  for (auto c : text) crc.updateCrc(static_cast<uint8_t>(c));
  RR32Can::RR32Can.HandlePacket(RR32Can::util::Config_Data_Stream(text.size(), crc.getCrc()));
  char reply[160];
  for (size_t i = 0; i < text.size(); i += 8) {
    char data[9]{};
    text.copy(data, 8, i);
    RR32Can::RR32Can.HandlePacket(RR32Can::util::Config_Data_Stream(data));
    while (bridge.takeReply(reply, sizeof(reply))) {
      replies.emplace_back(reply);
    }
  }
}
}  // namespace

class SerialBridgeTest : public testing::Test {
 protected:
  void SetUp() override {
    mockMillisEnabled = true;
    mockMillis = 100;
    ON_CALL(master.getInputState().encoder, setPosition(testing::_))
        .WillByDefault([this](long value) { position = value; });
    ON_CALL(master.getInputState().encoder, getPosition()).WillByDefault([this]() {
      return position;
    });
    master.begin(settings, turnouts, actions);
    RR32Can::Station::CallbackStruct callbacks;
    callbacks.tx = &tx;
    callbacks.engine = &master;
    callbacks.system = &master;
    RR32Can::RR32Can.begin(0, callbacks);
    ON_CALL(tx, SendPacket(testing::_)).WillByDefault([this](const RR32Can::CanFrame& frame) {
      sent.push_back(frame);
    });
  }

  void TearDown() override {
    RR32Can::RR32Can.AbortCurrentConfigRequest();
    mockMillisEnabled = false;
  }

  void submitList() {
    application::controller::SerialBridge::Request request{};
    request.operation = application::controller::SerialBridge::Operation::List;
    ASSERT_TRUE(bridge.submit(request));
    bridge.loop(master);
  }

  void submitSelect(const char* name) {
    application::controller::SerialBridge::Request request{};
    request.operation = application::controller::SerialBridge::Operation::Select;
    strncpy(request.name, name, RR32Can::kEngineNameLength);
    ASSERT_TRUE(bridge.submit(request));
    bridge.loop(master);
  }

  void select() {
    submitSelect("Test engine");
    feed("[lokomotive]\n.uid=0x1234\n.adresse=0x12\n.typ=dcc\n");
    master.loop();
  }

  void synchronize() {
    master.setLocoVelocity(0x1234, 321);
    master.setLocoDirection(0x1234, RR32Can::EngineDirection::FORWARD);
    master.loop();
  }

  std::vector<std::string> replies() {
    std::vector<std::string> result;
    char text[160];
    while (bridge.takeReply(text, sizeof(text))) {
      result.emplace_back(text);
    }
    return result;
  }

  long position = 0;
  testing::NiceMock<SettingsStorageCbkMock> settings;
  testing::NiceMock<TurnoutMapStorageCbkMock> turnouts;
  testing::NiceMock<ActionlistStorageCbkMock> actions;
  testing::NiceMock<StationTxCbkMock> tx;
  application::controller::MasterControl master;
  application::controller::SerialBridge bridge;
  std::vector<RR32Can::CanFrame> sent;
};

TEST_F(SerialBridgeTest, SelectionWaitsForBothStateRepliesAndDiscardsOldRotation) {
  select();
  ASSERT_EQ(master.activeLocomotive(), nullptr);
  position = 900;
  master.loop();
  master.setLocoVelocity(0x9999, 111);
  master.setLocoDirection(0x1234, RR32Can::EngineDirection::FORWARD);
  master.loop();
  ASSERT_EQ(master.activeLocomotive(), nullptr);
  master.setLocoVelocity(0x1234, 321);
  master.loop();
  ASSERT_NE(master.activeLocomotive(), nullptr);
  EXPECT_EQ(position, 321);
  EXPECT_EQ(master.getInputState().lastEncoderState.position, 321);
  bridge.loop(master);
  const auto messages = replies();
  ASSERT_GE(messages.size(), 2u);
  EXPECT_EQ(messages.back(), "Locomotive selected and synchronized.");
  EXPECT_STREQ(master.getDisplayModel().getWritableBuffer(0), "Test engine");
  EXPECT_STREQ(master.activeLocomotive()->getName(), "Test engine");
}

TEST_F(SerialBridgeTest, TimeoutLeavesIdleAndAllowsRetry) {
  submitSelect("Missing");
  EXPECT_FALSE(master.selectLocomotive("Other"));
  mockMillis += 15000;
  master.loop();
  EXPECT_EQ(master.getUIMode(), application::controller::MasterControl::UIMode::IDLE);
  EXPECT_EQ(master.activeLocomotive(), nullptr);
  bridge.loop(master);
  const auto messages = replies();
  ASSERT_FALSE(messages.empty());
  EXPECT_EQ(messages.back(), "Selection failed; no locomotive selected.");
  EXPECT_TRUE(master.selectLocomotive("Retry"));
}

TEST_F(SerialBridgeTest, MissingStateFeedbackTimesOutWithoutEnablingControl) {
  select();
  master.setLocoVelocity(0x1234, 321);
  mockMillis += 15000;
  master.loop();
  EXPECT_EQ(master.getUIMode(), application::controller::MasterControl::UIMode::IDLE);
  EXPECT_EQ(master.activeLocomotive(), nullptr);
}

TEST_F(SerialBridgeTest, PressDuringSynchronizationIsDiscarded) {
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
      EXPECT_EQ(frame.data.dlc, 4);
    }
  }
}

TEST_F(SerialBridgeTest, MissingAndCorruptLocomotiveDataNeverBecomeActive) {
  submitSelect("Missing");
  feed("[ERROR]\n.reason=unknown\n");
  master.loop();
  EXPECT_EQ(master.getUIMode(), application::controller::MasterControl::UIMode::IDLE);
  bridge.loop(master);

  submitSelect("Corrupt");
  feed("[lokomotive]\n.uid=0x1234\n", true);
  master.loop();
  EXPECT_EQ(master.getUIMode(), application::controller::MasterControl::UIMode::IDLE);
  EXPECT_EQ(master.activeLocomotive(), nullptr);
}

TEST_F(SerialBridgeTest, ListStreamsMoreThan256SparseEntriesAndPreservesSelection) {
  select();
  synchronize();
  bridge.loop(master);
  replies();

  submitList();
  EXPECT_TRUE(master.configBusy());
  EXPECT_FALSE(master.selectLocomotive("Other"));

  std::string text = "[lokliste]\n";
  for (unsigned i = 0; i < 300; ++i) {
    text += ".idx=" + std::to_string(i * 1000) + "\n.name=" + nameOf(i) + "\n";
  }
  std::vector<std::string> messages;
  feedDraining(text, bridge, messages);
  bridge.loop(master);
  EXPECT_FALSE(master.configBusy());
  for (auto& message : replies()) {
    messages.push_back(message);
  }
  ASSERT_EQ(messages.size(), 302u);
  EXPECT_EQ(messages[0],
            "Downloading complete locomotive list (entries provisional until completion).");
  EXPECT_EQ(messages[1], "loco 0 \"Engine 0\"");
  EXPECT_EQ(messages[300], "loco 299000 \"Engine 299\"");
  EXPECT_NE(messages.back().find("loco list complete: 300 entries"), std::string::npos);
  ASSERT_NE(master.activeLocomotive(), nullptr);
  EXPECT_STREQ(master.activeLocomotive()->getName(), "Test engine");
}

TEST_F(SerialBridgeTest, EmptyListAndLastEntryCompleteCorrectly) {
  submitList();
  feed("[lokliste]\n");
  bridge.loop(master);
  auto messages = replies();
  ASSERT_GE(messages.size(), 2u);
  EXPECT_NE(messages.back().find("loco list complete: 0 entries"), std::string::npos);

  submitList();
  feed("[lokliste]\n.idx=99\n.name=Only engine\n");
  bridge.loop(master);
  messages = replies();
  ASSERT_EQ(messages.size(), 3u);
  EXPECT_EQ(messages[1], "loco 99 \"Only engine\"");
  EXPECT_NE(messages.back().find("loco list complete: 1 entries"), std::string::npos);
}

TEST_F(SerialBridgeTest, ListErrorsTimeoutAndOverflowReportIncomplete) {
  submitList();
  feed("[lokliste]\n.idx=1\n.name=Engine\n", true);
  bridge.loop(master);
  EXPECT_NE(replies().back().find("INCOMPLETE"), std::string::npos);

  submitList();
  feed("[ERROR]\n.reason=unknown\n");
  bridge.loop(master);
  EXPECT_NE(replies().back().find("INCOMPLETE"), std::string::npos);

  submitList();
  mockMillis += 15000;
  bridge.loop(master);
  EXPECT_NE(replies().back().find("INCOMPLETE"), std::string::npos);

  submitList();
  std::string text = "[lokliste]\n";
  for (unsigned i = 0; i < 100; ++i) {
    text += ".idx=" + std::to_string(i) + "\n.name=Engine\n";
  }
  feed(text);
  bridge.loop(master);
  replies();
  bridge.loop(master);
  auto messages = replies();
  ASSERT_FALSE(messages.empty());
  EXPECT_NE(messages.back().find("INCOMPLETE"), std::string::npos);
}

TEST_F(SerialBridgeTest, BusyConfigurationRejectsSelectionAndMenuList) {
  submitList();
  submitSelect("Other");
  bridge.loop(master);
  const auto messages = replies();
  ASSERT_FALSE(messages.empty());
  EXPECT_EQ(messages.back(), "Cannot select: configuration download busy.");
  const auto mode = master.getUIMode();
  master.enterLocoList();
  EXPECT_EQ(master.getUIMode(), mode);
  feed("[lokliste]\n");
  bridge.loop(master);
}

TEST_F(SerialBridgeTest, ConsoleApplicationValidatesArgumentsAndQueuesRequests) {
  application::ConsoleApplications::Loco::Setup(bridge);
  char loco[] = "loco";
  char list[] = "list";
  char* listArgs[] = {loco, list};
  EXPECT_EQ(application::ConsoleApplications::Loco::LocoMain(2, listArgs), 0);

  char select[] = "select";
  char name[] = "Engine Name";
  char* selectArgs[] = {loco, select, name};
  EXPECT_EQ(application::ConsoleApplications::Loco::LocoMain(3, selectArgs), 0);

  char bad[] = "unknown";
  char* badArgs[] = {loco, bad};
  EXPECT_NE(application::ConsoleApplications::Loco::LocoMain(2, badArgs), 0);

  char tooLong[RR32Can::kEngineNameLength + 2];
  memset(tooLong, 'x', sizeof(tooLong) - 1);
  tooLong[sizeof(tooLong) - 1] = '\0';
  char selectTooLong[] = "select";
  char* tooLongArgs[] = {loco, selectTooLong, tooLong};
  EXPECT_NE(application::ConsoleApplications::Loco::LocoMain(3, tooLongArgs), 0);
}
