#include <cstring>
#include <string>

#include "RR32Can/RR32Can.h"
#include "RR32CanEngineDb/util/Crc.h"
#include "MocksAndFixtures.h"

namespace {
// Feed the same framed text stream that the station receives over CAN/Wi-Fi.
void receiveStream(const std::string& text, bool validChecksum = true) {
  RR32Can::Crc crc;
  crc.reset();
  for (unsigned char ch : text) {
    crc.updateCrc(ch);
  }
  const uint16_t checksum = crc.getCrc() ^ (validChecksum ? 0 : 1);
  RR32Can::CanFrame frame{{RR32Can::Command::CONFIG_DATA_STREAM, 0}, {}};
  frame.data.dlc = 7;
  frame.data.setLocid(static_cast<uint32_t>(text.size()));
  frame.data.data[4] = checksum >> 8;
  frame.data.data[5] = checksum;
  RR32Can::RR32Can.HandlePacket(frame);
  for (size_t offset = 0; offset < text.size(); offset += 8) {
    frame.data.reset();
    frame.data.dlc = 8;
    const size_t count = std::min(size_t(8), text.size() - offset);
    memcpy(frame.data.data, text.data() + offset, count);
    RR32Can::RR32Can.HandlePacket(frame);
  }
}

class LocoDownloadTest : public MainFixture {
 public:
  void SetUp() override {
    MainFixture::SetUp();
    list.begin();
    EXPECT_CALL(txCbk, SendPacket(::testing::_))
        .WillRepeatedly([](const RR32Can::CanFrame& frame) {
          EXPECT_EQ(frame.id.getCommand(), RR32Can::Command::REQUEST_CONFIG_DATA);
          EXPECT_EQ(std::string(frame.data.dataAsString(), 8), "lokliste");
        });
  }

  void TearDown() override { RR32Can::RR32Can.AbortCurrentConfigRequest(); }

  void complete(const std::string& text, bool validChecksum = true) {
    receiveStream(text, validChecksum);
    list.loop(masterControl.getInputState(), masterControl);
  }

  application::controller::LocoList list;
};

TEST_F(LocoDownloadTest, DownloadsSparseListAndBrowsesWithoutAnotherRequest) {
  list.requestDownload();
  EXPECT_EQ(list.getSelectedEngine(), nullptr);
  complete("[lokliste]\n .idx=0\n .name=First\n .idx=5\n .name=Second\n");
  ASSERT_EQ(list.getTotalMenuLength(), 2);
  ASSERT_NE(list.getSelectedEngine(), nullptr);
  EXPECT_STREQ(list.getSelectedEngine()->getName(), "First");
  application::controller::AbstractMenu::MenuItems_t page{};
  page.offset = 1;
  page.numItems = DISPLAY_LINES;
  list.getMenuItems(page);
  ASSERT_EQ(page.numItems, 1);
  EXPECT_STREQ(page.items[0], "Second");
}

TEST_F(LocoDownloadTest, RepeatedRequestReplacesPreviousList) {
  list.requestDownload();
  complete("[lokliste]\n .idx=0\n .name=Old\n");
  list.requestDownload();
  complete("[lokliste]\n .idx=2\n .name=New\n");
  ASSERT_EQ(list.getTotalMenuLength(), 1);
  ASSERT_NE(list.getSelectedEngine(), nullptr);
  EXPECT_STREQ(list.getSelectedEngine()->getName(), "New");
}

TEST_F(LocoDownloadTest, EmptyListCannotBeSelected) {
  list.requestDownload();
  complete("");
  EXPECT_EQ(list.getTotalMenuLength(), 0);
  EXPECT_EQ(list.getSelectedEngine(), nullptr);
}

TEST_F(LocoDownloadTest, FailedOrOversizedDownloadsCannotBeSelected) {
  list.requestDownload();
  complete("[lokliste]\n .idx=0\n .name=Invalid\n", false);
  EXPECT_EQ(list.getSelectedEngine(), nullptr);
  list.requestDownload();
  complete("[lokliste]\n .idx=0\n .name=First\n .idx=256\n .name=Overflow\n");
  EXPECT_EQ(list.getTotalMenuLength(), 0);
  EXPECT_EQ(list.getSelectedEngine(), nullptr);
}
}  // namespace
