#include "preview_selection.h"

#include "directory_controller.h"

#include <sys/stat.h>

void PreviewSelection::setQuickLookOpen(bool open) {
  if (quick_look_open_ == open) {
    return;
  }
  quick_look_open_ = open;
  controller_.preview()->setQuickLookActive(open);
  emit controller_.quickLookOpenChanged();
}
void PreviewSelection::invalidate() {
  ++preview_revision_;
  syncPreviewTarget();
}
void PreviewSelection::syncPreviewTarget() {
  const auto source = navigation_.currentSourceIndex();
  const auto path = source.data(DirectoryModel::PathRole).toString();
  // Quick Look stays pinned to its original file when the listing changes externally.
  if (!source.isValid() || path != preview_target_path_) {
    setQuickLookOpen(false);
  }
  const auto mode = source.data(DirectoryModel::ModeRole).toUInt();
  navigation_.watchFile(S_ISREG(mode) ? path : QString{});
  if (!source.isValid()) {
    if (!preview_target_path_.isEmpty()) {
      preview_target_path_.clear();
      controller_.preview()->clear();
    }
    return;
  }
  preview_target_path_ = path;
  controller_.preview()->setTarget(
      path, source.data(DirectoryModel::IsDirRole).toBool(), source.data(DirectoryModel::SizeRole).toLongLong(),
      source.data(DirectoryModel::ModifiedRole).toDateTime(), mode,
      source.data(DirectoryModel::StatFailedRole).toBool(), source.data(DirectoryModel::StatErrorRole).toString(),
      source.data(DirectoryModel::IconNameRole).toString(), preview_revision_,
      source.data(DirectoryModel::NameRole).toString(), source.data(DirectoryModel::NativePathRole).toByteArray());
}
bool PreviewSelection::canPreviewSelection() const {
  const auto source = navigation_.currentSourceIndex();
  return source.isValid() && controller_.preview()->hasEntry() && controller_.preview()->quickLookEligible() &&
         !source.data(DirectoryModel::StatFailedRole).toBool();
}
