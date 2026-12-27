#include "places/bookmark_store.h"

#include "settings/toml_document.h"

#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QFileInfo>

#include <algorithm>

namespace BookmarkStore {
namespace Config = HoloNight::Config;
namespace {

constexpr auto kVersionKey = "version";
constexpr auto kBookmarksKey = "bookmarks";
constexpr auto kPathKey = "path";
constexpr auto kNameKey = "name";
constexpr int kVersion = 1;

}  // namespace

// "~/..." (home-relative) or "/..." (absolute) only (REQ-F-009); anything else (relative, $VAR,
// bare "~") is rejected and reported by the caller.
QString resolvePath(const QString& raw) {
  if (raw.contains(QChar::Null) || QFile::decodeName(QFile::encodeName(raw)) != raw) {
    return {};
  }
  if (raw.startsWith(QLatin1String("~/"))) {
    return QDir::cleanPath(QDir::homePath() + raw.mid(1));
  }
  if (raw.startsWith(u'/')) {
    return QDir::cleanPath(raw);
  }
  return {};
}

namespace {
class Messages final : public WarningSink {
 public:
  QStringList lines;
  void warn(const QString& message) override { lines.append(message); }
};
std::vector<Bookmark> parse(const QString& path, const TomlDocument::ParseResult& parsed, WarningSink& warnings) {
  if (!parsed.file_exists) {
    return {};  // REQ-F-011: silent, no file created
  }
  if (!parsed.diagnostics.empty()) {
    const auto& error = parsed.diagnostics.front();
    warnings.warn(QStringLiteral("%1: line %2: %3").arg(path).arg(error.line).arg(error.message));
    return {};  // REQ-F-012
  }
  const auto& doc = parsed.document;
  const auto version = doc.value({}, QLatin1String(kVersionKey));
  if (version.type != TomlValue::Type::Integer || version.int_value != kVersion) {
    warnings.warn(QStringLiteral("%1: unsupported places version").arg(path));
    return {};  // REQ-F-013
  }
  // Unknown top-level keys (REQ-F-015): anything other than "version"/"bookmarks". An array of
  // tables (bookmarks) is not itself a table node, so it surfaces from rootKeys(), not sections().
  for (const auto& key : doc.rootKeys()) {
    if (key == QLatin1String(kVersionKey) || key == QLatin1String(kBookmarksKey)) {
      continue;
    }
    warnings.warn(QStringLiteral("%1: line %2: unknown key \"%3\"").arg(path).arg(doc.value({}, key).line).arg(key));
  }
  for (const auto& key : doc.sections()) {
    if (key == QLatin1String(kBookmarksKey)) {
      continue;
    }
    warnings.warn(QStringLiteral("%1: line %2: unknown key \"%3\"").arg(path).arg(doc.sectionLine(key)).arg(key));
  }
  std::vector<Bookmark> result;
  const auto count = doc.arrayOfTablesSize(QLatin1String(kBookmarksKey));
  result.reserve(static_cast<std::size_t>(std::max(0, count)));
  for (int i = 0; i < count; ++i) {
    const auto line = doc.arrayOfTablesLine(QLatin1String(kBookmarksKey), i);
    const auto pathValue = doc.arrayOfTablesValue(QLatin1String(kBookmarksKey), i, QLatin1String(kPathKey));
    if (pathValue.type != TomlValue::Type::String) {
      warnings.warn(QStringLiteral("%1: line %2: bookmark missing a valid \"path\"").arg(path).arg(line));
      continue;  // REQ-F-014
    }
    const auto resolved = resolvePath(pathValue.string_value);
    if (resolved.isEmpty()) {
      warnings.warn(QStringLiteral("%1: line %2: bookmark path \"%3\" is not absolute or ~/-relative")
                        .arg(path)
                        .arg(line)
                        .arg(pathValue.string_value));
      continue;  // REQ-F-009/014
    }
    const auto nameValue = doc.arrayOfTablesValue(QLatin1String(kBookmarksKey), i, QLatin1String(kNameKey));
    const auto name =
        nameValue.type == TomlValue::Type::String ? nameValue.string_value : QFileInfo(resolved).fileName();
    for (const auto& key : doc.arrayOfTablesKeys(QLatin1String(kBookmarksKey), i)) {
      if (key == QLatin1String(kPathKey) || key == QLatin1String(kNameKey)) {
        continue;
      }
      warnings.warn(QStringLiteral("%1: line %2: unknown key \"%3\" in bookmark").arg(path).arg(line).arg(key));
    }
    result.push_back({
        .entry = static_cast<std::size_t>(i),
        .spelling = pathValue.string_value,
        .custom_name = nameValue.string_value,
        .name = name,
        .path = resolved,
    });  // REQ-F-015
  }
  return result;
}

bool validVersion(const Config::DocumentSnapshot& document) {
  return !document.revision.exists || document.value({"version"}) == Config::Value{std::int64_t{1}};
}
}  // namespace

std::vector<Bookmark> read(const QString& path, WarningSink& warnings) {
  return parse(path, TomlDocument::parseFile(path), warnings);
}

State decode(Config::DocumentSnapshot document) {
  State state;
  state.document = std::move(document);
  if (!state.document.revision.exists) {
    state.valid = true;
    return state;
  }
  auto parsed = TomlDocument::parse(QByteArray::fromStdString(state.document.revision.bytes));
  Messages messages;
  state.entries = parse(QString::fromStdString(state.document.path.string()), parsed, messages);
  state.warnings = std::move(messages.lines);
  const auto version = parsed.document.value({}, QStringLiteral("version"));
  state.valid = parsed.diagnostics.empty() && version.type == TomlValue::Type::Integer && version.int_value == kVersion;
  if (!state.valid) {
    state.problem = state.warnings.value(0);
  } else if (state.document.revision.bytes.size() > 65536) {
    state.problem =
        QCoreApplication::translate("BookmarkStore", "Bookmarks are read-only because places.toml exceeds 64 KiB.");
  } else if (!Config::tableEntries(state.document, {"bookmarks"}) ||
             std::ranges::contains(parsed.document.sections(), QStringLiteral("bookmarks"))) {
    state.valid = false;
    state.problem = QCoreApplication::translate(
        "BookmarkStore", "Expected an array of tables in places.toml. Fix bookmarks before saving.");
  }
  state.count = static_cast<std::size_t>(parsed.document.arrayOfTablesSize(QStringLiteral("bookmarks")));
  return state;
}

State load(const QString& path) {
  auto result = Config::readDocument(path.toStdString());
  if (result) {
    return decode(std::move(*result.value));
  }
  if (result.diagnostics.front().code == Config::ErrorCode::TooLarge) {
    QFile file(path);
    if (file.open(QIODevice::ReadOnly)) {
      const auto bytes = file.readAll();
      if (file.error() == QFileDevice::NoError && bytes.size() > 65536) {
        Config::DocumentSnapshot large;
        large.path = path.toStdString();
        large.revision = {.exists = true, .bytes = bytes.toStdString()};
        return decode(std::move(large));
      }
    }
  }
  State state;
  const auto& error = result.diagnostics.front();
  state.problem = QStringLiteral("%1: line %2: %3")
                      .arg(path)
                      .arg(error.position.value_or(Config::SourcePosition{}).line)
                      .arg(QString::fromStdString(error.message));
  state.warnings.append(state.problem);
  return state;
}

Config::SaveResult save(const QString& path, const Config::TableEdit& edit) {
  Config::DocumentSchema schema;
  schema.validate_domain = [](const Config::DocumentSnapshot& document) {
    std::vector<Config::Diagnostic> errors;
    if (!validVersion(document) || !Config::tableEntries(document, {"bookmarks"})) {
      Config::Diagnostic diagnostic;
      diagnostic.message = "Invalid places.toml version or bookmark collection";
      errors.push_back(diagnostic);
    }
    return errors;
  };
  Config::EditBatch scalars;
  const auto& base = edit.reviewed ? *edit.reviewed : edit.baseline;
  // A version-only document can disappear during the first addition. The
  // scalar edit converges without touching an existing version assignment.
  if (!base.value(edit.key)) {
    scalars.push_back({.key = {"version"}, .baseline = std::nullopt, .pending = std::int64_t{1}});
  }
  return Config::saveTables(path.toStdString(), edit, scalars, schema);
}
}  // namespace BookmarkStore
