#include "drive_icon.h"

#include "icon_theme_fixtures.h"
#include "storage_fixtures.h"

#include <gtest/gtest.h>

TEST(DriveIcon, ClassifiesMediaBeforeRotation) {
  QTemporaryDir root;
  ASSERT_TRUE(files_test::writeIconTheme(root, "complete",
                                         {
                                             "drive-optical-symbolic",
                                             "drive-optical",
                                             "drive-removable-symbolic",
                                             "drive-removable",
                                             "media-flash-sd-mmc-symbolic",
                                             "media-flash-memory-stick-symbolic",
                                             "media-flash-smart-media",
                                             "media-flash-smart-media-symbolic",
                                             "media-flash-symbolic",
                                             "media-floppy-symbolic",
                                             "drive-harddisk-symbolic",
                                             "drive-ssd-symbolic",
                                             "drive-ssd",
                                             "drive-removable-media-symbolic",
                                         }));
  const auto restore = files_test::scopedIconTheme({root.path()}, "complete");
  auto drive = files_test::storageDrive();
  EXPECT_EQ(resolveDriveIcon(std::nullopt), "drive-removable-media-symbolic");
  EXPECT_EQ(resolveDriveIcon(drive), "drive-removable-media-symbolic");
  drive.rotationRate = 7200;
  EXPECT_EQ(resolveDriveIcon(drive), "drive-harddisk-symbolic");
  drive.rotationRate = -1;
  EXPECT_EQ(resolveDriveIcon(drive), "drive-harddisk-symbolic");
  drive.rotationRate = 0;
  EXPECT_EQ(resolveDriveIcon(drive), "drive-ssd-symbolic");
  drive.mediaCompatibility = {"flash", "flash_sd", "flash_sdhc"};
  EXPECT_EQ(resolveDriveIcon(drive), "media-flash-sd-mmc-symbolic");
  drive.mediaCompatibility.append("flash_mmc");
  EXPECT_EQ(resolveDriveIcon(drive), "media-flash-symbolic");
  drive.mediaCompatibility = {"flash_sd", "flash_other"};
  EXPECT_EQ(resolveDriveIcon(drive), "media-flash-symbolic");
  drive.media = "flash_mmc";
  EXPECT_EQ(resolveDriveIcon(drive), "media-flash-sd-mmc-symbolic");
  drive.media = "flash_ms";
  EXPECT_EQ(resolveDriveIcon(drive), "media-flash-memory-stick-symbolic");
  drive.media = "flash_sm";
  EXPECT_EQ(resolveDriveIcon(drive), "media-flash-smart-media");
  drive.media = "flash_cf";
  EXPECT_EQ(resolveDriveIcon(drive), "media-flash-symbolic");
  for (const auto* token : {"floppy", "floppy_zip", "floppy_jaz"}) {
    drive.media = token;
    EXPECT_EQ(resolveDriveIcon(drive), "media-floppy-symbolic");
  }
  drive.mediaCompatibility.append("thumb");
  EXPECT_EQ(resolveDriveIcon(drive), "drive-removable-symbolic");
  drive.media = "optical_bd";
  EXPECT_EQ(resolveDriveIcon(drive), "drive-optical-symbolic");
  drive.media.clear();
  drive.optical = true;
  EXPECT_EQ(resolveDriveIcon(drive), "drive-optical-symbolic");
}

TEST(DriveIcon, UsesOrderedAlternatives) {
  QTemporaryDir root;
  ASSERT_TRUE(files_test::writeIconTheme(root, "partial",
                                         {
                                             "media-optical",
                                             "drive-removable-media-usb-pendrive",
                                             "media-flash",
                                             "drive-harddisk-solidstate",
                                             "drive-harddisk-symbolic",
                                             "drive-removable-media",
                                         }));
  const auto restore = files_test::scopedIconTheme({root.path()}, "partial");
  auto drive = files_test::storageDrive();
  drive.rotationRate = 0;
  EXPECT_EQ(resolveDriveIcon(drive), "drive-harddisk-solidstate");
  drive.media = "optical";
  EXPECT_EQ(resolveDriveIcon(drive), "media-optical");
  drive.media = "thumb";
  EXPECT_EQ(resolveDriveIcon(drive), "drive-removable-media-usb-pendrive");
  drive.media = "flash_sd";
  EXPECT_EQ(resolveDriveIcon(drive), "media-flash");
  drive.media = "floppy";
  EXPECT_EQ(resolveDriveIcon(drive), "drive-removable-media");
}
