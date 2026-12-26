#pragma once

#include "name_validator.h"

#include <QList>
#include <QObject>
#include <QString>
#include <QStringList>
#include <QtQml/qqmlregistration.h>
#include <QtTypes>

#include <HolonightFileBrowser/selection_session.h>

// The NORMAL/VISUAL/SEARCH/INSERT mode state machine (docs/sdd/vim-modal-editing/SPEC.md). Owned
// as a value member of DirectoryController, structurally analogous to PreviewService, but kept
// free of any pointer into DirectoryModel/DirectoryProxyModel: every method that needs directory
// context (paths, an existing entry's name, the currently visible name list) takes it as a plain
// value parameter, so this class stays constructible and testable in isolation. It never touches
// the filesystem itself — commitInsert() returns a description of the action to perform;
// DirectoryController executes it (REQ-F-041: synchronous, direct calls, no TaskManager).
class VimModeController : public QObject {
  Q_OBJECT

  Q_PROPERTY(Mode currentMode READ currentMode NOTIFY changed)

  Q_PROPERTY(int visualAnchorRow READ visualAnchorRow NOTIFY changed)
  Q_PROPERTY(bool hasSelectionContext READ hasSelectionContext NOTIFY changed)
  Q_PROPERTY(int selectedCount READ selectedCount NOTIFY changed)

  Q_PROPERTY(int editingRow READ editingRow NOTIFY changed)
  Q_PROPERTY(bool editingIsCreate READ editingIsCreate NOTIFY changed)
  Q_PROPERTY(QString insertText READ insertText NOTIFY changed)
  Q_PROPERTY(int insertCursorPosition READ insertCursorPosition NOTIFY changed)
  Q_PROPERTY(bool insertValid READ insertValid NOTIFY changed)
  Q_PROPERTY(QString insertErrorMessage READ insertErrorMessage NOTIFY changed)
  Q_PROPERTY(bool insertCreatesDirectory READ insertCreatesDirectory NOTIFY changed)

  Q_PROPERTY(QString searchQuery READ searchQuery NOTIFY changed)
  Q_PROPERTY(QList<int> searchMatchPositions READ searchMatchPositions NOTIFY changed)
  Q_PROPERTY(int searchBestRow READ searchBestRow NOTIFY changed)
  Q_PROPERTY(QList<int> searchMatchRows READ searchMatchRows NOTIFY changed)

 public:
  enum class Mode : quint8 { Normal, Visual, Search, Insert, Mark };
  Q_ENUM(Mode)
  enum class CreationIntent : quint8 { Automatic, File, Folder };
  Q_ENUM(CreationIntent)
  enum class InsertKind : quint8 { Prepend, Append, CreateBelow, CreateAbove };
  Q_ENUM(InsertKind)
  enum class InsertCommitAction : quint8 { None, Touch, Rename, CreateDirectory, CreateFile };
  Q_ENUM(InsertCommitAction)

  struct InsertCommitResult {
    InsertCommitAction action = InsertCommitAction::None;
    QString old_path;
    QString new_path;
  };

  explicit VimModeController(QObject* parent = nullptr);

  [[nodiscard]] Mode currentMode() const {
    if (mode_ == Mode::Insert || mode_ == Mode::Search) {
      return mode_;
    }
    if (selection_.mode() == HolonightFileBrowser::SelectionSession::Mode::Visual) {
      return Mode::Visual;
    }
    if (selection_.mode() == HolonightFileBrowser::SelectionSession::Mode::Mark) {
      return Mode::Mark;
    }
    return Mode::Normal;
  }
  [[nodiscard]] HolonightFileBrowser::SelectionSession* selection() { return &selection_; }
  [[nodiscard]] const HolonightFileBrowser::SelectionSession* selection() const { return &selection_; }

  // VISUAL — REQ-F-018 through REQ-F-023
  [[nodiscard]] int visualAnchorRow() const { return selection_.anchorRow(); }
  [[nodiscard]] int selectedCount() const;
  [[nodiscard]] bool hasSelectionContext() const {
    return selectedCount() > 0 || currentMode() == Mode::Mark || currentMode() == Mode::Visual;
  }
  Q_INVOKABLE [[nodiscard]] bool isRowSelected(int row) const;
  Q_INVOKABLE void enterVisual(int currentRow);
  Q_INVOKABLE void extendVisual(int newRow);
  // Vim's `o` in VISUAL: the selection stays, its moving end becomes the old anchor.
  void swapVisualEnds();
  Q_INVOKABLE void exitVisual();

  // INSERT — REQ-F-006 through REQ-F-017, REQ-F-030 through REQ-F-042
  [[nodiscard]] int editingRow() const { return editing_row_; }
  [[nodiscard]] bool editingIsCreate() const;
  [[nodiscard]] QString insertText() const { return insert_text_; }
  [[nodiscard]] int insertCursorPosition() const { return insert_cursor_position_; }
  [[nodiscard]] bool insertValid() const { return insert_validation_.valid; }
  [[nodiscard]] QString insertErrorMessage() const { return insert_validation_.error_message; }
  [[nodiscard]] bool insertCreatesDirectory() const { return insert_validation_.creates_directory; }
  Q_INVOKABLE void enterInsert(InsertKind kind, int row, const QString& directoryPath, const QString& existingName,
                               CreationIntent intent = CreationIntent::Automatic);
  Q_INVOKABLE void setInsertText(const QString& text);
  // Returns the filesystem action DirectoryController must now perform, or
  // InsertCommitAction::None when validation still fails (mode stays Insert; REQ-F-037/038).
  Q_INVOKABLE VimModeController::InsertCommitResult commitInsert();
  Q_INVOKABLE void cancelInsert();
  // REQ-F-039/040: called by DirectoryController after attempting the filesystem action —
  // success returns to NORMAL; failure keeps INSERT active with a permission-specific message.
  Q_INVOKABLE void reportCommitFailed(const QString& message);
  Q_INVOKABLE void reportCommitSucceeded();

  // SEARCH — REQ-F-024 through REQ-F-029
  [[nodiscard]] QList<int> searchMatchPositions() const { return search_match_positions_; }
  void updateSearchPositions(const QString& name);
  void refreshSearch(const QStringList& visibleNames);
  void resetSearch();
  [[nodiscard]] QString searchQuery() const { return search_query_; }
  [[nodiscard]] int searchBestRow() const { return search_best_row_; }
  [[nodiscard]] QList<int> searchMatchRows() const { return search_match_rows_; }
  Q_INVOKABLE void enterSearch(int currentRow);
  Q_INVOKABLE void setSearchQuery(const QString& query, const QStringList& visibleNames);
  Q_INVOKABLE [[nodiscard]] int advanceSearchMatch(int currentRow, bool forward) const;
  Q_INVOKABLE void commitSearch();
  // Returns the row the cursor should be restored to.
  Q_INVOKABLE int cancelSearch();

 signals:
  void changed();

 private:
  void resetInsertState();
  void validateInsert();
  CreationIntent intent_ = CreationIntent::Automatic;

  Mode mode_ = Mode::Normal;

  HolonightFileBrowser::SelectionSession selection_;

  InsertKind insert_kind_ = InsertKind::Prepend;
  int editing_row_ = -1;
  QString insert_text_;
  int insert_cursor_position_ = 0;
  QString insert_directory_path_;
  QString insert_self_name_;
  NameValidationResult insert_validation_;

  QString search_query_;
  QString committed_query_;
  QList<int> search_match_positions_;
  int search_pre_row_ = -1;
  int search_best_row_ = -1;
  QList<int> search_match_rows_;
};

Q_DECLARE_METATYPE(VimModeController::InsertCommitResult)
