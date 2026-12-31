#include "path_finder_model.h"

#include "path_index_store.h"
#include "settings/general_settings.h"
#include "settings/header_settings.h"
#include "settings/search_settings.h"
#include "settings/warning_sink.h"
#include "settings/xdg_paths.h"

#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QLockFile>
#include <QSaveFile>

namespace {
constexpr qsizetype maxEntries = 256;
constexpr qsizetype maxBytes = 1024 * 1024;

QVector<HolonightSearch::Selection> readHistory(const QString& path) {
  QFile file(path);
  QVector<HolonightSearch::Selection> history;
  if (!file.open(QIODevice::ReadOnly) || file.size() > maxBytes) {
    return history;
  }
  const auto rows = QJsonDocument::fromJson(file.readAll()).array();
  for (const auto& value : rows) {
    const auto row = value.toArray();
    if (row.size() != 4 || history.size() == maxEntries) {
      break;
    }
    const auto source = row[0].toString();
    if (source == "files" || source == "directories") {
      history.append({
          .source = source,
          .id = QString::fromLatin1(QByteArray::fromHex(row[1].toString().toLatin1())),
          .query = row[2].toString(),
          .timestampMs = row[3].toInteger(),
      });
    }
  }
  return history;
}
}  // namespace

PathFinderModel::PathFinderModel(QObject* parent) : BrowserPathFinderModel(parent) { configure(); }
PathFinderModel::PathFinderModel(PathScanFunction scanner, QObject* parent)
    : BrowserPathFinderModel(std::move(scanner), parent) {
  configure();
}
void PathFinderModel::configure() {
  setCachePath(PathIndexStore::cachePath());
  history_path_ = XdgPaths::stateDirPath() + QStringLiteral("/finder-history.json");
  history_ = readHistory(history_path_);
  setBoostProvider([this](const QString& query) {
    return HolonightSearch::selectionBoosts(history_, query, QDateTime::currentMSecsSinceEpoch());
  });
  StderrWarningSink selectionWarnings;
  const auto basePath = XdgPaths::configFilePath();
  const auto overridePath = XdgPaths::sessionOverridePath(basePath, selectionWarnings);
  setConfigurationLoader([basePath, overridePath] {
    SearchConfiguration result;
    result.valid = true;
    SettingsRegistry registry;
    GeneralSettings::declare(registry);
    HeaderSettings::declare(registry);
    SearchSettings::declare(registry);
    for (const auto& path : {basePath, overridePath}) {
      if (path.isEmpty()) {
        continue;
      }
      const auto parsed = TomlDocument::parseFile(path);
      if (!parsed.diagnostics.empty()) {
        result.valid = false;
      }
      for (const auto& diagnostic : parsed.diagnostics) {
        result.diagnostics.append(QStringLiteral("%1:%2: %3")
                                      .arg(path)
                                      .arg(diagnostic.line)
                                      .arg(tr("Cannot read search configuration (%1). Retaining the last valid policy.")
                                               .arg(diagnostic.message)));
      }
      const auto source = path == basePath ? SettingSource::ConfigFile : SettingSource::SessionOverride;
      if (parsed.diagnostics.empty()) {
        for (const auto& diagnostic : registry.apply(parsed.document, source)) {
          result.diagnostics.append(QStringLiteral("%1:%2: %3").arg(path).arg(diagnostic.line).arg(diagnostic.message));
        }
      }
    }
    if (result.valid) {
      result.exclusions = SearchSettings::read(registry).exclusions();
    }
    StderrWarningSink warnings;
    for (const auto& diagnostic : result.diagnostics) {
      warnings.warn(diagnostic);
    }
    return result;
  });
}

void PathFinderModel::recordSelection(const QByteArray& native, bool directory, const QString& acceptedQuery) {
  const auto query = HolonightSearch::normalizedQuery(acceptedQuery);
  if (query.isEmpty() || query.size() > 512 || native.isEmpty() || native.size() > 4096) {
    return;
  }
  QLockFile lock(history_path_ + QStringLiteral(".lock"));
  const bool writable = QDir().mkpath(QFileInfo(history_path_).absolutePath()) && lock.tryLock();
  if (writable) {
    history_ = readHistory(history_path_);
  }
  history_.prepend({
      .source = directory ? QStringLiteral("directories") : QStringLiteral("files"),
      .id = QString::fromLatin1(native),
      .query = query,
      .timestampMs = QDateTime::currentMSecsSinceEpoch(),
  });
  if (history_.size() > maxEntries) {
    history_.resize(maxEntries);
  }
  if (!writable) {
    return;
  }
  QJsonArray rows;
  for (const auto& selection : std::as_const(history_)) {
    rows.append(QJsonArray{
        selection.source,
        QString::fromLatin1(selection.id.toLatin1().toHex()),
        selection.query,
        selection.timestampMs,
    });
  }
  const auto bytes = QJsonDocument(rows).toJson(QJsonDocument::Compact);
  QSaveFile file(history_path_);
  if (bytes.size() <= maxBytes && file.open(QIODevice::WriteOnly) && file.write(bytes) == bytes.size()) {
    file.commit();
  }
}
