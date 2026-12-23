#pragma once

#include <StorageTypes.h>
#include <optional>

[[nodiscard]] QString resolveDriveIcon(const std::optional<HoloNight::System::StorageDrive>& drive);
