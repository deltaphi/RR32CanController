#include "gtest/gtest.h"

#include "application/ports/Storage.h"
#include "application/ports/TransportPort.h"
#include "application/services/ConnectionService.h"
#include "application/services/SettingsService.h"

#include <vector>

namespace {

class FakeTransport : public application::ports::TransportPort {
 public:
  bool start() override {
    operational = true;
    ++startCount;
    return true;
  }
  void stop() override {
    operational = false;
    ++stopCount;
  }
  bool isOperational() const override { return operational; }
  bool send(const RR32Can::Identifier& id, const RR32Can::Data& data) override {
    sent.push_back({id, data});
    return true;
  }
  void loop() override { ++loopCount; }
  const char* name() const override { return name_; }
  void deliverToHandler(const Frame& frame) { deliver(frame); }

  const char* name_ = "fake";
  bool operational = false;
  int startCount = 0;
  int stopCount = 0;
  int loopCount = 0;
  std::vector<RR32Can::CanFrame> sent;
};

class FakeSettingsStore : public application::ports::SettingsStore {
 public:
  void store(const application::model::Settings* const data) override {
    stored = *data;
    ++storeCount;
  }
  bool load(application::model::Settings* data) override {
    *data = stored;
    return true;
  }
  size_t loadData(application::model::Settings* data) override {
    *data = stored;
    return sizeof(*data);
  }

  application::model::Settings stored;
  int storeCount = 0;
};

RR32Can::CanFrame makeFrame() {
  RR32Can::Data data;
  data.reset();
  data.dlc = 1;
  data.data[0] = 0x42;
  return {RR32Can::Identifier::GetIdentifier(0x1234), data};
}

}  // namespace

TEST(ConnectionServiceTest, StartsOnlySelectedTransportAndSwitchesCleanly) {
  FakeTransport can;
  FakeTransport wifi;
  application::services::ConnectionService service(can, wifi);

  service.begin(application::model::Settings::CommunicationChannel_t::CAN);
  EXPECT_TRUE(can.isOperational());
  EXPECT_FALSE(wifi.isOperational());
  EXPECT_EQ(wifi.stopCount, 1);

  service.setChannel(application::model::Settings::CommunicationChannel_t::WIFI);
  EXPECT_FALSE(can.isOperational());
  EXPECT_TRUE(wifi.isOperational());
  EXPECT_EQ(can.stopCount, 1);
  EXPECT_EQ(wifi.startCount, 1);

  // Setting the same channel again must not restart transports.
  service.setChannel(application::model::Settings::CommunicationChannel_t::WIFI);
  EXPECT_EQ(wifi.startCount, 1);
}

TEST(ConnectionServiceTest, SendsOnActiveTransportAndForwardsReceivedFrames) {
  FakeTransport can;
  FakeTransport wifi;
  application::services::ConnectionService service(can, wifi);
  service.setFrameHandler([](const RR32Can::CanFrame&) {});

  service.begin(application::model::Settings::CommunicationChannel_t::CAN);
  EXPECT_TRUE(service.send(makeFrame()));
  EXPECT_EQ(can.sent.size(), 1u);
  EXPECT_TRUE(wifi.sent.empty());

  service.setChannel(application::model::Settings::CommunicationChannel_t::WIFI);
  EXPECT_TRUE(service.send(makeFrame()));
  EXPECT_EQ(wifi.sent.size(), 1u);

  int received = 0;
  service.setFrameHandler([&received](const RR32Can::CanFrame&) { ++received; });
  can.deliverToHandler(makeFrame());
  wifi.deliverToHandler(makeFrame());
  EXPECT_EQ(received, 2);
}

TEST(SettingsServiceTest, LoadsAndPersistsThroughStoragePort) {
  FakeSettingsStore store;
  store.stored.communicationChannel =
      application::model::Settings::CommunicationChannel_t::WIFI;
  application::services::SettingsService service(store);

  service.begin();
  EXPECT_EQ(service.channel(), application::model::Settings::CommunicationChannel_t::WIFI);

  service.setChannel(application::model::Settings::CommunicationChannel_t::CAN);
  service.save();
  EXPECT_EQ(store.storeCount, 1);
  EXPECT_EQ(store.stored.communicationChannel,
            application::model::Settings::CommunicationChannel_t::CAN);
}
