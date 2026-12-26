#include "gtest/gtest.h"

#include <Arduino.h>
#include "driver/twai.h"
#include "hal/canManager.h"

namespace {
int installResult;
int startResult;
int uninstallResult;
int installCalls;
int startCalls;
int stopCalls;
int uninstallCalls;
int statusCalls;
}  // namespace

int twai_driver_install(const twai_general_config_t*, const twai_timing_config_t*,
                        const twai_filter_config_t*) {
  ++installCalls;
  return installResult;
}
int twai_start() {
  ++startCalls;
  return startResult;
}
int twai_stop() {
  ++stopCalls;
  return ESP_OK;
}
int twai_driver_uninstall() {
  ++uninstallCalls;
  return uninstallResult;
}
int twai_get_status_info(twai_status_info_t* status) {
  ++statusCalls;
  *status = {TWAI_STATE_RUNNING, 0, 0};
  return ESP_OK;
}
int twai_receive(twai_message_t*, unsigned) { return -1; }
int twai_transmit(const twai_message_t*, unsigned) { return ESP_OK; }

class CanManagerTest : public testing::Test {
 protected:
  void SetUp() override {
    installResult = startResult = uninstallResult = ESP_OK;
    installCalls = startCalls = stopCalls = uninstallCalls = statusCalls = 0;
    manager.begin();
  }
  canManager manager;
};

TEST_F(CanManagerTest, InstallFailureReportsErrorWithoutPollingDriver) {
  installResult = -1;
  manager.startCan();
  EXPECT_FALSE(manager.isActive());
  EXPECT_EQ(startCalls, 0);
  EXPECT_TRUE(manager.hasError());
  manager.loop();
  EXPECT_EQ(statusCalls, 0);
  manager.stopCan();
  EXPECT_FALSE(manager.hasError());
  EXPECT_EQ(stopCalls, 0);
  EXPECT_EQ(uninstallCalls, 0);
}

TEST_F(CanManagerTest, FailedStartUninstallsAndSuccessfulRetryClearsError) {
  startResult = -1;
  manager.startCan();
  EXPECT_FALSE(manager.isActive());
  EXPECT_EQ(uninstallCalls, 1);
  EXPECT_TRUE(manager.hasError());
  startResult = ESP_OK;
  manager.startCan();
  EXPECT_TRUE(manager.isActive());
  EXPECT_FALSE(manager.hasError());
  manager.startCan();
  EXPECT_EQ(installCalls, 2);
  manager.stopCan();
  EXPECT_FALSE(manager.isActive());
  EXPECT_EQ(stopCalls, 1);
  EXPECT_EQ(uninstallCalls, 2);
}

TEST_F(CanManagerTest, FailedCleanupIsRetriedBeforeReinstalling) {
  startResult = uninstallResult = -1;
  manager.startCan();
  manager.startCan();
  EXPECT_EQ(installCalls, 1);
  EXPECT_EQ(uninstallCalls, 2);
  startResult = uninstallResult = ESP_OK;
  manager.startCan();
  EXPECT_TRUE(manager.isActive());
  EXPECT_EQ(installCalls, 2);
  EXPECT_EQ(uninstallCalls, 3);
}
