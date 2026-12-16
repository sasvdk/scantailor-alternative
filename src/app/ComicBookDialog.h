#ifndef SCANTAILOR_APP_COMICBOOKDIALOG_H_
#define SCANTAILOR_APP_COMICBOOKDIALOG_H_

#include <QDialog>
#include <QFocusEvent>
#include <QKeyEvent>
#include <QLineEdit>
#include <QResizeEvent>
#include <QHash>
#include <QPixmap>
#include <QStringList>
#include <array>
#include <functional>
#include <vector>

#include "ComicBook.h"
#include "ComicBookExport.h"

class QCheckBox;
class QComboBox;
class QFrame;
class QLabel;
class QProgressBar;
class QPushButton;
class QSlider;
class QSpinBox;
class QStackedWidget;
class QToolButton;
class QWidget;
class QScrollArea;
class QHBoxLayout;
class QVBoxLayout;
class QGridLayout;
class QMenu;

namespace comic_ui {
class CoverTile;

// A folder path that shows its middle elided while it is not being edited, so a long path keeps
// its drive and its last folders readable. path() is the full path, also while elided.
class PathEdit : public QLineEdit {
 public:
  explicit PathEdit(QWidget* parent) : QLineEdit(parent) {}
  std::function<void(const QString& path)> edited;

  QString path() const { return m_path; }
  void setPath(const QString& path) {
    m_path = path;
    setToolTip(path);
    if (hasFocus()) {
      if (QLineEdit::text() != path)
        QLineEdit::setText(path);
    } else {
      showElided();
    }
  }

 protected:
  void focusInEvent(QFocusEvent* e) override {
    QLineEdit::setText(m_path);
    QLineEdit::focusInEvent(e);
  }
  void focusOutEvent(QFocusEvent* e) override {
    QLineEdit::focusOutEvent(e);
    const QString typed = QLineEdit::text().trimmed();
    if (typed != m_path) {
      m_path = typed;
      setToolTip(m_path);
      if (edited)
        edited(m_path);
    }
    showElided();
  }
  void keyPressEvent(QKeyEvent* e) override {
    if (e->key() == Qt::Key_Return || e->key() == Qt::Key_Enter) {
      clearFocus();  // commits through focusOutEvent; does not press the dialog's default button
      return;
    }
    QLineEdit::keyPressEvent(e);
  }
  void resizeEvent(QResizeEvent* e) override {
    QLineEdit::resizeEvent(e);
    if (!hasFocus())
      showElided();
  }

 private:
  void showElided() {
    const int room = contentsRect().width() - 2 * 4 - textMargins().left() - textMargins().right();
    QLineEdit::setText(fontMetrics().elidedText(m_path, Qt::ElideMiddle, room > 40 ? room : 40));
    setCursorPosition(0);
  }
  QString m_path;
};
}  // namespace comic_ui

/**
 * Tools > Create comic book file: four covers (front, inner front, inner back, back) around the
 * project's finished pages, converted to JPG and packed as CBR (RAR 4, stored) or CBZ.
 */
class ComicBookDialog : public QDialog {
  Q_OBJECT

 public:
  // Check programs reach private state only through this class (ComicBookDialogTestAccess.h).
  class TestAccess;

  struct Context {
    std::function<QString()> projectName;
    std::function<QString()> projectFolder;
    std::function<QStringList()> pageFiles;  // finished pages in project order
    std::function<int()> pagesNotCurrent;    // pages whose output is not up to date, -1 unknown
    std::function<comic::Settings()> settings;
    std::function<void(const comic::Settings&)> setSettings;
    std::function<void()> processPages;  // renders the pages that are not up to date, in the background
    std::function<void()> stopProcessing;
    std::function<int()> projectDpi;  // the output DPI most pages use; 0: unknown
    // A page dragged from the page list onto a cover (1.0.82): removes it from the project and
    // returns its scan file, or an empty string and the reason it can't be a cover.
    std::function<QString(const QByteArray& page, QString* error)> pageToCover;
  };

  ComicBookDialog(QWidget* parent, Context context);

  // The same actions as dropping files or dragging a tile (used by the checks too).
  void addCoverFiles(const QStringList& files, int startSlot = -1);
  void setCoverFile(int slot, const QString& file);
  // The file dialog filter for covers. It stays one translated string, so keep it in step with
  // comic::coverExtensions().
  QString coverFileFilter() const;
  void moveCover(int from, int to);
  void undoCovers();

  ComicExportJob buildJob(bool makeArchive, QString* error) const;
  QString archivePath() const;
  QString previewText() const;
  const comic::Settings& settings() const { return m_s; }
  QString assignmentText() const;
  bool exportRunning() const;

  // Background processing of the pages that are not up to date (1.0.59): the window stays open.
  void processingProgress(int done, int total);
  void processingFinished(bool stopped);
  bool processingRunning() const { return m_processing; }

  // The project changed while the window is open (1.0.82): count the pages that are not up to
  // date again, a moment later, so a burst of changes refreshes it once.
  void scheduleRefresh();

  bool pageToCover(int slot, const QByteArray& page);
  QStringList m_coverProblems;  // the notes of the last page-to-cover drop

 protected:
  void showEvent(QShowEvent* event) override;
  void closeEvent(QCloseEvent* event) override;
  void resizeEvent(QResizeEvent* event) override;

 private:
  void build();
  QWidget* buildSetupPage();
  // The pieces of the setup page, in the order buildSetupPage calls them.
  QLabel* sectionLabel(const QString& title, QWidget* parent) const;
  QFont previewFont() const;
  void addCoversHeader(QWidget* content, QVBoxLayout* v);
  void createDefaultsButton(QWidget* content);
  void chooseCoverFiles();
  void saveAsDefaultForNewProjects();
  void resetToMyDefaults();
  void resetToOriginalSettings();
  void addCoverRow(QWidget* content, QVBoxLayout* v);
  void createCoverTile(int slot, QWidget* row, QHBoxLayout* rowLayout);
  void onCoverFilesDropped(int target, const QStringList& files);
  void chooseCoverFile(int slot);
  QFrame* buildPagesCard(QWidget* row);
  QPixmap pagesStackPixmap() const;
  void addCoverStatusFrames(QWidget* content, QVBoxLayout* v);
  void createAssignedFrame(QWidget* content);
  void createWarningFrame(QWidget* content);
  void onProcessButtonClicked();
  void addIssueDetails(QWidget* content, QVBoxLayout* v);
  QVBoxLayout* buildNamesColumn(QWidget* content);
  QHBoxLayout* buildPatternRow(QWidget* content);
  QHBoxLayout* buildSpacesRow(QWidget* content);
  QVBoxLayout* buildJpgColumn(QWidget* content);
  QHBoxLayout* buildProfileRow(QWidget* content);
  QMenu* buildProfileMenu();
  void saveProfileAsNew();
  void updateCurrentProfile();
  void deleteCurrentProfile();
  QHBoxLayout* buildQualityRow(QWidget* content);
  QWidget* buildMoreOptions(QWidget* content);
  void onJpegOptionsChanged();
  void addArchiveSection(QWidget* content, QVBoxLayout* v);
  void createFormatButtons(QWidget* content);
  QGridLayout* buildFileGrid(QWidget* content);
  void browseForFolder();
  void createFilePreviewLabels(QWidget* content);
  void addFooter(QWidget* page, QVBoxLayout* pageLayout);
  QWidget* buildProgressPage();
  QWidget* buildDonePage();
  void loadFromProject();
  void commit();
  void refreshCovers();
  void refreshPagesState();
  QTimer* m_refreshTimer = nullptr;
  void refreshNames();
  void refreshJpeg();
  void refreshFormat();
  void refreshCount();
  // "3 files: 1 cover and 2 pages", the one wording of the size of a comic book file.
  static QString contentsText(int files, int covers, int pages);
  void applyProfile(int index);
  void startExport(bool makeArchive);
  void onProgress(int step, int done, int total, const QString& current);
  void onFinished(const ComicExportResult& result);
  QPixmap thumbnail(const QString& path);
  bool coverReadable(const QString& path);  // checked once per file version, then remembered
  QPixmap previewPixmap(const QString& path, const QSize& box);
  void showCoverPreview(int slot, bool show);
  void openCover(int slot);
  void editCover(int slot);    // in the image editor from Settings
  void editLabel(int slot);    // the cover's label in the file names inside
  QString saveFolder() const;  // the folder of the comic book file
  QString projectFolder() const;
  QString projectName() const;
  void setFolder(const QString& folder);
  QToolButton* codesButton(QLineEdit* target, bool inner, QWidget* parent);  // Codes ▾ for a name pattern
  void showNotice(const QString& text);
  void syncFields();  // every field from m_s
  void scheduleFit();
  void fitToContent();                    // the window never smaller than its content (while the screen allows)
  std::vector<int> readingOrder() const;  // slots and -1 (pages), only what is present
  QColor accent() const;
  QColor muted() const;
  bool dark() const;

  Context m_ctx;
  comic::Settings m_s;
  QStringList m_pageFiles;
  int m_notCurrent = -1;
  std::array<QString, comic::kSlots> m_undo;
  bool m_canUndo = false;
  QStringList m_assignNotes;
  std::vector<comic::Profile> m_profiles;
  bool m_updating = false;
  QHash<QString, QPixmap> m_thumbs;
  QHash<QString, bool> m_readable;
  QHash<QString, QPixmap> m_previews;
  QLabel* m_coverPreview = nullptr;
  std::function<void(const QString& path)> m_openFile, m_editFile;  // opens a cover in its program (checks replace it)
  bool m_fitPending = false;
  ComicBookExport* m_export = nullptr;
  bool m_exportMakesArchive = true;

  QStackedWidget* m_stack = nullptr;
  std::array<comic_ui::CoverTile*, comic::kSlots> m_tiles{};
  QLabel* m_pagesCount = nullptr;
  QFrame* m_assigned = nullptr;
  QLabel* m_assignedText = nullptr;
  QFrame* m_warning = nullptr;
  QPushButton* m_processButton = nullptr;
  bool m_processing = false;
  QLabel* m_warningText = nullptr;
  QLineEdit* m_pattern = nullptr;
  QComboBox* m_spaces = nullptr;
  QSpinBox* m_digits = nullptr;
  QLabel* m_preview = nullptr;
  QComboBox* m_profile = nullptr;
  QToolButton* m_profileMenu = nullptr;
  QLabel* m_profileChanged = nullptr;
  QSlider* m_quality = nullptr;
  QLabel* m_qualityValue = nullptr;
  QPushButton* m_more = nullptr;
  QWidget* m_moreOptions = nullptr;
  QCheckBox *m_limitHeight = nullptr, *m_noSubsampling = nullptr, *m_gray = nullptr, *m_progressive = nullptr,
            *m_dpi = nullptr, *m_projectDpi = nullptr;
  QSpinBox* m_maxHeight = nullptr;
  QToolButton *m_cbr = nullptr, *m_cbz = nullptr;
  comic_ui::PathEdit* m_folder = nullptr;
  QLineEdit* m_filePattern = nullptr;  // the comic book file's name pattern
  QToolButton *m_fileCodes = nullptr, *m_innerCodes = nullptr, *m_defaults = nullptr;
  QLabel *m_filePreview = nullptr, *m_fileWarnings = nullptr, *m_innerWarnings = nullptr, *m_notice = nullptr;
  QScrollArea* m_scroll = nullptr;
  QWidget* m_content = nullptr;
  QHBoxLayout* m_footerLayout = nullptr;
  QLabel* m_formatNote = nullptr;
  QCheckBox *m_keepJpg = nullptr, *m_comicInfo = nullptr;
  QLineEdit *m_series = nullptr, *m_volume = nullptr, *m_number = nullptr, *m_year = nullptr, *m_month = nullptr,
            *m_day = nullptr, *m_publisher = nullptr;
  QLabel* m_count = nullptr;
  QPushButton *m_jpgOnly = nullptr, *m_create = nullptr;

  std::array<QLabel*, 4> m_stepIcons{};
  std::array<QLabel*, 4> m_stepTexts{};
  std::array<QLabel*, 4> m_stepCounts{};
  QProgressBar* m_progressBar = nullptr;
  QLabel* m_current = nullptr;

  QLabel *m_doneTitle = nullptr, *m_donePath = nullptr, *m_doneDetails = nullptr;
  QString m_donePathValue;
};

#endif  // SCANTAILOR_APP_COMICBOOKDIALOG_H_
