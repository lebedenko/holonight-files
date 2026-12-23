#include "drive_icon.h"

#include <QHash>
#include <QIcon>

#include <algorithm>
#include <cstdint>

namespace {
// Keep classification and candidate order aligned with Shell's StorageService.
enum class DeviceKind : std::uint8_t {
  Optical,
  Thumb,
  Sd,
  Mmc,
  CompactFlash,
  MemoryStick,
  SmartMedia,
  Flash,
  Floppy,
  Zip,
  Jaz,
  HardDisk,
  SolidState,
  Unknown,
};

QString firstIcon(const QStringList& names) {
  for (const auto& name : names) {
    // fromTheme alone can silently shorten a missing name to e.g. "drive".
    if (QIcon::hasThemeIcon(name)) {
      return name;
    }
  }
  return {};
}

DeviceKind classifyDevice(const HoloNight::System::StorageDrive& drive) {
  auto media = drive.mediaCompatibility;
  media.append(drive.media);
  const auto has = [&media](auto predicate) { return std::ranges::any_of(media, predicate); };
  static const QStringList opticalMedia = {
      "optical",
      "optical_cd",
      "optical_cd_r",
      "optical_cd_rw",
      "optical_dvd",
      "optical_dvd_r",
      "optical_dvd_rw",
      "optical_dvd_ram",
      "optical_dvd_plus_r",
      "optical_dvd_plus_rw",
      "optical_dvd_plus_r_dl",
      "optical_dvd_plus_rw_dl",
      "optical_bd",
      "optical_bd_r",
      "optical_bd_re",
      "optical_hddvd",
      "optical_hddvd_r",
      "optical_hddvd_rw",
      "optical_mo",
      "optical_mrw",
      "optical_mrw_w",
  };
  if (drive.optical || has([](const QString& token) { return opticalMedia.contains(token); })) {
    return DeviceKind::Optical;
  }
  if (media.contains(QStringLiteral("thumb"))) {
    return DeviceKind::Thumb;
  }
  static const QHash<QString, DeviceKind> cards = {
      {"flash_sd", DeviceKind::Sd},           {"flash_sdhc", DeviceKind::Sd},
      {"flash_sdxc", DeviceKind::Sd},         {"flash_sdio", DeviceKind::Sd},
      {"flash_sd_combo", DeviceKind::Sd},     {"flash_mmc", DeviceKind::Mmc},
      {"flash_cf", DeviceKind::CompactFlash}, {"flash_ms", DeviceKind::MemoryStick},
      {"flash_sm", DeviceKind::SmartMedia},
  };
  const auto formats = drive.media.isEmpty() ? drive.mediaCompatibility : QStringList{drive.media};
  DeviceKind card = DeviceKind::Unknown;
  bool otherFlash = false;
  for (const auto& token : formats) {
    const auto kind = cards.value(token, DeviceKind::Unknown);
    if (kind != DeviceKind::Unknown) {
      if (card != DeviceKind::Unknown && card != kind) {
        return DeviceKind::Flash;
      }
      card = kind;
    } else if (token.startsWith("flash_")) {
      otherFlash = true;
    }
  }
  // A generic "flash" capability adds no second card family.
  if (card != DeviceKind::Unknown && !otherFlash) {
    return card;
  }
  if (otherFlash || formats.contains("flash")) {
    return DeviceKind::Flash;
  }
  if (formats.contains("floppy_zip")) {
    return DeviceKind::Zip;
  }
  if (formats.contains("floppy_jaz")) {
    return DeviceKind::Jaz;
  }
  if (formats.contains("floppy")) {
    return DeviceKind::Floppy;
  }
  if (drive.rotationRate && (*drive.rotationRate > 0 || *drive.rotationRate == -1)) {
    return DeviceKind::HardDisk;
  }
  if (drive.rotationRate && *drive.rotationRate == 0) {
    return DeviceKind::SolidState;
  }
  return DeviceKind::Unknown;
}
}  // namespace

QString resolveDriveIcon(const std::optional<HoloNight::System::StorageDrive>& drive) {
  QString icon;
  switch (drive ? classifyDevice(*drive) : DeviceKind::Unknown) {
    case DeviceKind::Optical:
      icon = firstIcon({"drive-optical-symbolic", "drive-optical", "media-optical-symbolic", "media-optical"});
      break;
    case DeviceKind::Thumb:
      icon = firstIcon({
          "drive-removable-symbolic",
          "drive-removable",
          "drive-removable-media-usb-pendrive-symbolic",
          "drive-removable-media-usb-pendrive",
      });
      break;
    case DeviceKind::Sd:
    case DeviceKind::Mmc:
      icon = firstIcon({"media-flash-sd-mmc-symbolic", "media-flash-sd-mmc", "media-flash-symbolic", "media-flash"});
      break;
    case DeviceKind::MemoryStick:
      icon = firstIcon(
          {"media-flash-memory-stick-symbolic", "media-flash-memory-stick", "media-flash-symbolic", "media-flash"});
      break;
    case DeviceKind::SmartMedia:
      icon = firstIcon(
          {"media-flash-smart-media", "media-flash-smart-media-symbolic", "media-flash-symbolic", "media-flash"});
      break;
    case DeviceKind::CompactFlash:
    case DeviceKind::Flash:
      icon = firstIcon({"media-flash-symbolic", "media-flash"});
      break;
    case DeviceKind::Floppy:
    case DeviceKind::Zip:
    case DeviceKind::Jaz:
      icon = firstIcon({"media-floppy-symbolic", "media-floppy"});
      break;
    case DeviceKind::HardDisk:
      icon = firstIcon({"drive-harddisk-symbolic", "drive-harddisk"});
      break;
    case DeviceKind::SolidState:
      icon = firstIcon({
          "drive-ssd-symbolic",
          "drive-ssd",
          "drive-harddisk-solidstate-symbolic",
          "drive-harddisk-solidstate",
          "drive-harddisk-symbolic",
          "drive-harddisk",
      });
      break;
    case DeviceKind::Unknown:
      break;
  }
  if (!icon.isEmpty()) {
    return icon;
  }
  return firstIcon({QStringLiteral("drive-removable-media-symbolic"), QStringLiteral("drive-removable-media")});
}
