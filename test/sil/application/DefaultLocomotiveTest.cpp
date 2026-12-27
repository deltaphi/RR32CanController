#include "gtest/gtest.h"
#include "hal/storage/DefaultLocomotive.h"

class DefaultLocomotiveTest : public testing::Test {
 protected:
  void SetUp() override {
    Preferences::values.clear();
    Preferences::fail = false;
    ASSERT_TRUE(storage.begin());
  }
  hal::storage::DefaultLocomotive storage;
  char name[RR32Can::kEngineNameLength + 1]{};
};

TEST_F(DefaultLocomotiveTest, SaveSurvivesNewHandleAndForgetRemovesOnlyDefault) {
  ASSERT_TRUE(storage.load(name));
  EXPECT_STREQ(name, "");
  ASSERT_TRUE(storage.save("Engine one"));
  hal::storage::DefaultLocomotive rebooted;
  ASSERT_TRUE(rebooted.begin());
  ASSERT_TRUE(rebooted.load(name));
  EXPECT_STREQ(name, "Engine one");
  Preferences::values["rr32-controller/unrelated"] = "keep";
  ASSERT_TRUE(rebooted.forget());
  ASSERT_TRUE(storage.load(name));
  EXPECT_STREQ(name, "");
  EXPECT_EQ(Preferences::values.at("rr32-controller/unrelated"), "keep");
  EXPECT_TRUE(storage.forget());
}

TEST_F(DefaultLocomotiveTest, FailedSaveAndDeletePreservePreviousDefault) {
  ASSERT_TRUE(storage.save("Previous"));
  Preferences::fail = true;
  EXPECT_FALSE(storage.save("Replacement"));
  EXPECT_FALSE(storage.forget());
  Preferences::fail = false;
  ASSERT_TRUE(storage.load(name));
  EXPECT_STREQ(name, "Previous");
}

TEST_F(DefaultLocomotiveTest, InvalidRecordsAndNamesAreRejected) {
  EXPECT_FALSE(storage.save(""));
  const std::string oversized(RR32Can::kEngineNameLength + 1, 'x');
  EXPECT_FALSE(storage.save(oversized.c_str()));
  Preferences::values["rr32-controller/loco-v1"] = oversized;
  EXPECT_FALSE(storage.load(name));
  EXPECT_STREQ(name, "");
  Preferences::values["rr32-controller/loco-v1"] = "";
  EXPECT_FALSE(storage.load(name));
}
