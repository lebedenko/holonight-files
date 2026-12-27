#pragma once

#include "places/bookmark_store.h"

#include <QHash>
#include <QObject>

#include <holonight/document_watcher.h>

class BookmarkEditor : public QObject {
  Q_OBJECT
  Q_PROPERTY(int generation READ generation NOTIFY changed)
  Q_PROPERTY(bool busy READ busy NOTIFY changed)
  Q_PROPERTY(QString problem READ problem NOTIFY changed)
 public:
  enum class Action : quint8 { Add, Rename, Edit, MoveUp, MoveDown, Remove };
  Q_ENUM(Action)
  BookmarkEditor(const QString& path, std::shared_ptr<WarningSink> warnings, QObject* parent);
  void start(QHash<QString, QString> reserved, bool synchronous);
  [[nodiscard]] int generation() const { return generation_; }
  [[nodiscard]] bool busy() const { return busy_; }
  [[nodiscard]] QString problem() const { return problem_; }
  [[nodiscard]] const auto& visible() const { return visible_; }
  Q_INVOKABLE bool begin(int generation, const QString& identity, Action action, const QString& initialPath);
  Q_INVOKABLE QString submit(const QString& path, const QString& name);
  Q_INVOKABLE void cancel();
  Q_INVOKABLE void retry();
  Q_INVOKABLE void keepMine();
  Q_INVOKABLE void reloadDisk();
 signals:
  void changed();
  void committed();
  void editRequested(BookmarkEditor::Action action, QString path, QString name);
  void conflict(QString original, QString external, QString pending);
  void failed(QString message);
  void notice(QString message);

 private:
  void reload();
  void adopt(BookmarkStore::State state);
  void finish();
  void saved(HoloNight::Config::SaveResult result);
  void prepare(std::size_t entry, Action action);
  Holonight::DocumentWatcher watcher_;
  std::shared_ptr<WarningSink> warnings_;
  QHash<QString, QString> reserved_;
  BookmarkStore::State state_;
  std::vector<BookmarkStore::Bookmark> visible_;
  std::optional<HoloNight::Config::TableEdit> pending_;
  std::optional<HoloNight::Config::DocumentSnapshot> external_;
  int generation_ = 0;
  std::optional<std::size_t> selected_;
  Action action_ = Action::Add;
  bool busy_ = false;
  bool dirty_ = false;
  QString problem_;
};
