#include "sidebar_devices_model.h"

#include <HolonightFileBrowser/storage/storage_policy.h>
#include <algorithm>

SidebarDevicesModel::SidebarDevicesModel(DevicesModel& source, HoloNight::System::StorageController& storage)
    : source_(source), storage_(storage) {
  connect(&source_, &DevicesModel::changed, this, &SidebarDevicesModel::refresh);
  connect(&source_, &DevicesModel::dataChanged, this, &SidebarDevicesModel::refresh);
  refresh();
}

int SidebarDevicesModel::rowCount(const QModelIndex& parent) const {
  return parent.isValid() ? 0 : static_cast<int>(rows_.size());
}

QHash<int, QByteArray> SidebarDevicesModel::roleNames() const {
  auto names = source_.roleNames();
  names.insert(kHeader, "driveHeader");
  names.insert(kExpanded, "expanded");
  names.insert(kGroupedPartition, "groupedPartition");
  return names;
}

int SidebarDevicesModel::findRow(const QString& target) const {
  for (int i = 0; i < rowCount(); ++i) {
    if (rows_[i].target == target) {
      return i;
    }
  }
  return -1;
}

bool SidebarDevicesModel::busy(const Row& row) const {
  return storage_.busy(row.drive) || storage_.busy(row.target) ||
         std::ranges::any_of(row.scope, [this](const QString& target) { return storage_.busy(target); });
}

QVariant SidebarDevicesModel::data(const QModelIndex& index, int role) const {
  if (!index.isValid() || index.row() >= rowCount()) {
    return {};
  }
  const auto& row = rows_[index.row()];
  const auto source = source_.index(row.source);
  switch (role) {
    case kHeader:
      return row.header;
    case kGroupedPartition:
      return row.partition;
    case kExpanded:
      return row.header && groups_.value(row.drive).expanded;
    case DevicesModel::DriveId:
      return row.drive;
    case DevicesModel::TargetId:
      return row.target;
    case DevicesModel::Name:
      return source.data(row.header ? DevicesModel::GroupLabel : DevicesModel::Name);
    case DevicesModel::Busy:
      return busy(row) || source.data(role).toBool();
    case DevicesModel::CanActivate:
      return !busy(row) && (row.header || source.data(role).toBool());
    case DevicesModel::RemovalVerb:
      return static_cast<int>(row.verb);
    case DevicesModel::RemovalLabel:
      if (row.verb == DevicesModel::NoVerb) {
        return QString{};
      }
      if (row.header) {
        return tr("Safely remove drive");
      }
      return row.partition ? tr("Unmount partition") : source.data(role);
    case DevicesModel::CapacityValid:
      return !row.header && source.data(role).toBool();
    default:
      return source.data(role);
  }
}

SidebarDevicesModel::Row SidebarDevicesModel::headerFor(const QString& drive, int first) const {
  Row header{.target = drive, .drive = drive, .source = first, .header = true, .scope = {}};
  const auto record = storage_.drives()->find(drive);
  if (!record) {
    return header;
  }
  const auto verb = StoragePolicy::removalVerb(*record, false);
  const bool power = verb == HoloNight::System::StorageOperation::PowerOff;
  header.scope = storage_.removalScope(drive, power);
  // Hidden volumes belong to the operation. Another drive in the same enclosure never does.
  const bool shared = std::ranges::any_of(storage_.drives()->items(), [&](const auto& other) {
    return other.id != drive && header.scope.contains(other.id);
  });
  if (verb && !shared) {
    header.verb = power ? DevicesModel::PowerOff : DevicesModel::Eject;
  }
  return header;
}

namespace {
DevicesModel::Verb partitionVerb(const HoloNight::System::StorageVolumeModel& volumes, const QString& target) {
  const auto volume = volumes.find(target);
  return volume && volume->canUnmount && !volume->mountPoints.isEmpty() ? DevicesModel::Unmount : DevicesModel::NoVerb;
}
}  // namespace

void SidebarDevicesModel::refresh() {
  QList<Row> rows;
  QHash<QString, Group> groups;
  for (int first = 0; first < source_.count();) {
    const auto drive = source_.index(first).data(DevicesModel::DriveId).toString();
    int end = first;
    bool mounted = false;
    while (end < source_.count() && source_.index(end).data(DevicesModel::DriveId).toString() == drive) {
      mounted |= source_.index(end).data(DevicesModel::Mounted).toBool();
      ++end;
    }
    const bool grouped = source_.index(first).data(DevicesModel::GroupStart).toBool();
    if (grouped || groups_.contains(drive)) {
      auto group = groups_.value(drive);
      if (group.mounted != mounted) {
        group = {.mounted = mounted, .expanded = mounted};
      }
      groups.insert(drive, group);
    }
    if (grouped) {
      rows.append(headerFor(drive, first));
    }
    const bool visible = !grouped || groups.value(drive).expanded;
    for (int i = first; visible && i < end; ++i) {
      const auto source = source_.index(i);
      const auto target = source.data(DevicesModel::TargetId).toString();
      const auto verb = grouped ? partitionVerb(*storage_.volumes(), target)
                                : static_cast<DevicesModel::Verb>(source.data(DevicesModel::RemovalVerb).toInt());
      rows.append(Row{.target = target, .drive = drive, .source = i, .partition = grouped, .verb = verb, .scope = {}});
    }
    first = end;
  }
  // Keep delegates alive on capacity, metadata and busy updates.
  const bool reset = !std::ranges::equal(rows_, rows, {}, &Row::target, &Row::target);
  if (reset) {
    beginResetModel();
  }
  rows_ = std::move(rows);
  groups_ = std::move(groups);
  if (reset) {
    endResetModel();
  } else if (!rows_.isEmpty()) {
    emit dataChanged(index(0), index(rowCount() - 1));
  }
}

void SidebarDevicesModel::activate(const QString& target) {
  const int position = findRow(target);
  if (position < 0 || !index(position).data(DevicesModel::CanActivate).toBool()) {
    return;
  }
  if (rows_[position].header) {
    auto& group = groups_[target];
    group.expanded = !group.expanded;
    refresh();
  } else {
    source_.activate(target);
  }
}

void SidebarDevicesModel::remove(const QString& target) {
  const int position = findRow(target);
  if (position < 0 || index(position).data(DevicesModel::Busy).toBool()) {
    return;
  }
  const auto row = rows_[position];
  if (row.verb == DevicesModel::NoVerb) {
    return;
  }
  if (row.partition) {
    storage_.unmount(target);
  } else if (!row.header) {
    source_.remove(target);
  } else if (row.verb == DevicesModel::PowerOff) {
    // Always submit the displayed scope. The controller rejects a changed scope before
    // unmounting, even if a new snapshot arrived before the shared model refreshed.
    const auto drive = storage_.drives()->find(target);
    if (drive && StoragePolicy::removalVerb(*drive, false) == HoloNight::System::StorageOperation::PowerOff) {
      storage_.powerOff(target, row.scope);
    }
  } else if (headerFor(target, row.source).verb == row.verb && storage_.removalScope(target, false) == row.scope) {
    storage_.eject(target);
  }
}
