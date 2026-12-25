#pragma once

#include <HolonightFileBrowser/storage/devices_model.h>

// Flat keyboard and display order over the shared model's contiguous, visible drive groups.
class SidebarDevicesModel : public QAbstractListModel {
  Q_OBJECT
 public:
  SidebarDevicesModel(DevicesModel& source, HoloNight::System::StorageController& storage);
  [[nodiscard]] int rowCount(const QModelIndex& parent = {}) const override;
  [[nodiscard]] QVariant data(const QModelIndex& index, int role) const override;
  [[nodiscard]] QHash<int, QByteArray> roleNames() const override;
  [[nodiscard]] int findRow(const QString& target) const;
  Q_INVOKABLE void activate(const QString& target);
  Q_INVOKABLE void remove(const QString& target);

 private:
  static constexpr int kHeader = DevicesModel::CapacityText + 1;
  static constexpr int kExpanded = kHeader + 1;
  static constexpr int kGroupedPartition = kExpanded + 1;
  struct Group {
    bool mounted = false;
    bool expanded = false;
  };
  struct Row {
    QString target;
    QString drive;
    int source = -1;
    bool header = false;
    bool partition = false;
    DevicesModel::Verb verb = DevicesModel::NoVerb;
    QStringList scope;
  };
  void refresh();
  [[nodiscard]] Row headerFor(const QString& drive, int first) const;
  [[nodiscard]] bool busy(const Row& row) const;
  DevicesModel& source_;
  HoloNight::System::StorageController& storage_;
  QHash<QString, Group> groups_;
  QList<Row> rows_;
};
