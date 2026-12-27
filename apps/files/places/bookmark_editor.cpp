#include "places/bookmark_editor.h"

#include <QCoreApplication>
#include <QFuture>
#include <QPromise>
#include <QThreadPool>

#include <algorithm>

namespace {
namespace Config = HoloNight::Config;
// Only immutable inputs cross to the worker. The context-bound continuation
// is discarded if the window goes away while the lock is held.
template <class Work, class Done>
void background(QObject* receiver, Work work, Done done) {
  QPromise<std::invoke_result_t<Work>> promise;
  promise.start();
  promise.future().then(receiver, std::move(done));
  QThreadPool::globalInstance()->start([task = std::move(work), result = std::move(promise)] mutable {
    result.addResult(task());
    result.finish();
  });
}
QString describe(const std::optional<Config::Value>& value) {
  if (!value) {
    return QCoreApplication::translate("BookmarkEditor", "(no bookmarks)");
  }
  return QString::fromStdString(std::get<Config::AggregateValue>(*value).toml);
}
}  // namespace

BookmarkEditor::BookmarkEditor(const QString& path, std::shared_ptr<WarningSink> warnings, QObject* parent)
    : QObject(parent), watcher_(path), warnings_(std::move(warnings)) {
  connect(&watcher_, &Holonight::DocumentWatcher::documentChanged, this, &BookmarkEditor::reload);
}

void BookmarkEditor::start(QHash<QString, QString> reserved, bool synchronous) {
  reserved_ = std::move(reserved);
  if (synchronous) {
    adopt(BookmarkStore::load(watcher_.path()));
  } else {
    reload();
  }
}

void BookmarkEditor::reload() {
  if (busy_ || pending_) {
    dirty_ = true;
    return;
  }
  busy_ = true;
  dirty_ = false;
  emit changed();
  background(
      this, [path = watcher_.path()] { return BookmarkStore::load(path); },
      [this](BookmarkStore::State state) {
        adopt(std::move(state));
        finish();
      });
}

void BookmarkEditor::finish() {
  busy_ = false;
  if (dirty_ && !pending_) {
    reload();
    return;
  }
  emit changed();
}

void BookmarkEditor::adopt(BookmarkStore::State state) {
  if (generation_ != 0 && state.valid && problem_ == state.problem &&
      state.document.revision == state_.document.revision) {
    return;
  }
  problem_ = state.problem;
  for (const auto& warning : state.warnings) {
    warnings_->warn(warning);
  }
  if (!problem_.isEmpty()) {
    emit notice(problem_);
  }
  if (!state.valid) {
    return;
  }
  state_ = std::move(state);
  ++generation_;
  visible_.clear();
  auto seen = reserved_;
  for (const auto& item : state_.entries) {
    if (seen.contains(item.path)) {
      warnings_->warn(
          QStringLiteral("%1: bookmark \"%2\" duplicates %3").arg(watcher_.path(), item.path, seen.value(item.path)));
      continue;
    }
    seen.insert(item.path, tr("an earlier bookmark"));
    visible_.push_back(item);
  }
  emit committed();
}

bool BookmarkEditor::begin(int generation, const QString& identity, Action action, const QString& initialPath) {
  if (busy_ || pending_ || generation != generation_) {
    return false;
  }
  if (!problem_.isEmpty()) {
    emit notice(problem_);
    return false;
  }
  auto found = std::ranges::find(visible_, identity, &BookmarkStore::Bookmark::path);
  const bool add = action == Action::Add;
  if (add != identity.isEmpty() || (!add && found == visible_.end())) {
    return false;
  }
  if ((action == Action::MoveUp && found == visible_.begin()) ||
      (action == Action::MoveDown && std::next(found) == visible_.end())) {
    return false;
  }
  action_ = action;
  selected_.reset();
  if (!add) {
    selected_ = static_cast<std::size_t>(found - visible_.begin());
  }
  prepare(add ? state_.count : found->entry, action);
  if (add || action == Action::Edit || action == Action::Rename) {
    emit editRequested(action, add ? initialPath : found->spelling, add ? QString{} : found->custom_name);
  } else {
    retry();
  }
  return true;
}

void BookmarkEditor::prepare(std::size_t entry, Action action) {
  pending_.emplace();
  pending_->key = {"bookmarks"};
  pending_->baseline = state_.document;
  auto& rows = pending_->rows;
  for (std::size_t index = 0; index < state_.count; ++index) {
    if (action != Action::Remove || entry != index) {
      rows.push_back({.source = index, .fields = {}});
    }
  }
  if (action == Action::Add) {
    rows.emplace_back();
  }
  if (action == Action::MoveUp || action == Action::MoveDown) {
    // Move the later visible row before the earlier one, keeping any
    // hidden duplicates behind their original first occurrence.
    const auto first = action == Action::MoveUp ? *selected_ - 1 : *selected_;
    const auto before = rows.begin() + static_cast<std::ptrdiff_t>(visible_[first].entry);
    const auto moving = rows.begin() + static_cast<std::ptrdiff_t>(visible_[first + 1].entry);
    std::rotate(before, moving, std::next(moving));
  }
}

QString BookmarkEditor::submit(const QString& path, const QString& name) {
  if (!pending_ || busy_ || (action_ != Action::Add && action_ != Action::Edit && action_ != Action::Rename)) {
    return tr("Bookmark editing is unavailable.");
  }
  const auto resolved = BookmarkStore::resolvePath(path);
  if (resolved.isEmpty()) {
    return tr("Enter an absolute path or a path starting with ~/.");
  }
  const auto* original = selected_ ? &visible_[*selected_] : nullptr;
  if (action_ == Action::Rename && original != nullptr && original->spelling != path) {
    return tr("Use Edit Bookmark to change the folder.");
  }
  if ((original == nullptr || original->path != resolved) &&
      (reserved_.contains(resolved) ||
       std::ranges::contains(state_.entries, resolved, &BookmarkStore::Bookmark::path))) {
    return tr("This folder is already in Places.");
  }
  auto& row = original == nullptr ? pending_->rows.back() : pending_->rows[original->entry];
  if (original == nullptr || original->spelling != path) {
    row.fields[{"path"}] = path.toStdString();
  }
  if (original == nullptr || original->custom_name != name) {
    if (!name.isEmpty()) {
      row.fields[{"name"}] = name.toStdString();
    } else if (original != nullptr) {
      row.fields[{"name"}] = std::nullopt;
    }
  }
  retry();
  return {};
}

void BookmarkEditor::retry() {
  if (!pending_ || busy_) {
    return;
  }
  busy_ = true;
  emit changed();
  background(
      this, [path = watcher_.path(), edit = *pending_] { return BookmarkStore::save(path, edit); },
      [this](Config::SaveResult result) { saved(std::move(result)); });
}

void BookmarkEditor::saved(Config::SaveResult result) {
  using Status = Config::SaveStatus;
  if (result.status == Status::Success || result.status == Status::DurabilityFailure) {
    pending_.reset();
    external_.reset();
    adopt(BookmarkStore::decode(std::move(*result.snapshot)));
    if (result.status == Status::DurabilityFailure) {
      emit notice(tr("Bookmarks were saved, but the directory could not be synchronized."));
    }
    finish();
    return;
  }
  dirty_ = true;
  finish();
  if (result.status == Status::Conflict && result.snapshot) {
    external_ = std::move(result.snapshot);
    const auto& changes = result.conflicts.front();
    emit conflict(describe(pending_->baseline.value(pending_->key)), describe(changes.disk), describe(changes.pending));
    return;
  }
  emit failed(tr("Could not save bookmarks. %1")
                  .arg(result.diagnostics.empty() ? tr("Check places.toml and try again.")
                                                  : QString::fromStdString(result.diagnostics.front().message)));
}

void BookmarkEditor::keepMine() {
  if (!pending_ || busy_ || !external_) {
    return;
  }
  pending_->reviewed = std::move(*external_);
  external_.reset();
  retry();
}

void BookmarkEditor::cancel() {
  if (busy_) {
    return;
  }
  pending_.reset();
  external_.reset();
  if (dirty_) {
    reload();
  }
}

void BookmarkEditor::reloadDisk() {
  dirty_ = true;
  cancel();
}
