// Copyright (C) 2019  Joseph Artsimovich <joseph.artsimovich@gmail.com>, 4lex4 <4lex49@zoho.com>
// Use of this source code is governed by the GNU GPLv3 license that can be found in the LICENSE file.

#ifndef SCANTAILOR_APP_NEWOPENPROJECTPANEL_H_
#define SCANTAILOR_APP_NEWOPENPROJECTPANEL_H_

#include <QColor>
#include <QWidget>

class QString;
class QVBoxLayout;
class QPushButton;
class QLabel;

/**
 * The home screen shown when no project is open. A sidebar lists the recent
 * projects; beside it a loupe-over-print illustration, the title and the
 * New and Open buttons. Colors follow the light or dark color scheme.
 */
class NewOpenProjectPanel : public QWidget {
  Q_OBJECT
 public:
  struct Theme {
    bool dark;
    QColor ground, sidebar, line, text, muted, accent, accentHover, onAccent, outline, rowHover, rowHighlight,
        rowHighlightLine, paper, paperLens, ink, inkLines, crop;
  };

  explicit NewOpenProjectPanel(QWidget* parent = nullptr);

 signals:

  void newProject();

  void openProject();

  void importPdf();

  void openRecentProject(const QString& projectFile);

 protected:
  void paintEvent(QPaintEvent*) override;

 private:
  void fillRecentProjects();

  void clearRecentProjects();

  Theme m_theme;
  QWidget* m_sidebar = nullptr;
  QVBoxLayout* m_recentList = nullptr;
  QPushButton* m_clearButton = nullptr;
};


#endif  // ifndef SCANTAILOR_APP_NEWOPENPROJECTPANEL_H_
