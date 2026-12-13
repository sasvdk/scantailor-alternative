// Copyright (C) 2019  Joseph Artsimovich <joseph.artsimovich@gmail.com>, 4lex4 <4lex49@zoho.com>
// Use of this source code is governed by the GNU GPLv3 license that can be found in the LICENSE file.

#include "NewOpenProjectPanel.h"

#include <QDateTime>
#include <QFile>
#include <QMovie>
#include <QPixmap>
#include <algorithm>
#include <QDir>
#include <QFileInfo>
#include <QHBoxLayout>
#include <QLabel>
#include <QLocale>
#include <QMessageBox>
#include <QPainter>
#include <QPainterPath>
#include <QPushButton>
#include <QVBoxLayout>

#include "ColorSchemeManager.h"
#include "RecentProjects.h"
#include "version.h"

namespace {
using Theme = NewOpenProjectPanel::Theme;

// The home screen lists at most this many recent projects.
const int kMaxRecent = 10;

Theme themeFor(const QPalette& palette) {
  const bool dark = ColorSchemeManager::isDarkPalette(palette);
  if (dark) {
    return {true,
            QColor("#15191c"),
            QColor("#1b2024"),
            QColor("#2b3237"),
            QColor("#e6eaec"),
            QColor("#a2abb0"),
            QColor("#3aa3ae"),
            QColor("#23808a"),
            QColor("#ffffff"),
            QColor("#3a454b"),
            QColor("#222a2f"),
            QColor("#1f3438"),
            QColor("#2c5156"),
            QColor("#d6c49c"),
            QColor("#e2d2ad"),
            QColor("#2e261f"),
            QColor("#7d6849"),
            QColor("#6b7479")};
  }
  return {false,
          QColor("#f4f2ee"),
          QColor("#fbfaf7"),
          QColor("#dedad2"),
          QColor("#1e2326"),
          QColor("#5d6467"),
          QColor("#1d6a73"),
          QColor("#175961"),
          QColor("#ffffff"),
          QColor("#c9cfd0"),
          QColor("#efeee9"),
          QColor("#e5f0f1"),
          QColor("#c4dcdf"),
          QColor("#ecdcb6"),
          QColor("#f1e3c1"),
          QColor("#3a3027"),
          QColor("#8c7550"),
          QColor("#9aa3a6")};
}

QString cssColor(const QColor& color) {
  return color.name(QColor::HexRgb);
}

/** When the project file was last saved, short: "16:28", "Yesterday", "12 Nov", "12 Nov 2024". */
QString savedWhen(const QDateTime& saved) {
  if (!saved.isValid()) {
    return QString();
  }
  const QDate today = QDate::currentDate();
  const QDate day = saved.date();
  const QLocale locale;
  if (day == today) {
    return locale.toString(saved.time(), QLocale::ShortFormat);
  }
  if (day == today.addDays(-1)) {
    return NewOpenProjectPanel::tr("Yesterday");
  }
  return locale.toString(day, day.year() == today.year() ? QStringLiteral("d MMM") : QStringLiteral("d MMM yyyy"));
}

/** One recent project: name and date on the first line, folder below. */
class RecentRow : public QPushButton {
 public:
  RecentRow(const QString& filePath, bool highlighted, const Theme& theme, QWidget* parent)
      : QPushButton(parent), m_theme(theme), m_highlighted(highlighted) {
    const QFileInfo info(filePath);
    m_name = info.completeBaseName().isEmpty() ? QStringLiteral("_") : info.completeBaseName();
    m_folder = QDir::toNativeSeparators(info.absolutePath());
    m_when = savedWhen(info.lastModified());
    setText(m_name);
    setToolTip(filePath);
    setAccessibleName(NewOpenProjectPanel::tr("Open recent project %1").arg(m_name));
    setCursor(Qt::PointingHandCursor);
    setFlat(true);
    setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
  }

  QSize sizeHint() const override {
    QFont bold(font());
    bold.setBold(true);
    return {200, QFontMetrics(bold).height() + fontMetrics().height() + 21};
  }

  QSize minimumSizeHint() const override { return sizeHint(); }

 protected:
  void paintEvent(QPaintEvent*) override {
    QPainter painter(this);
    painter.setRenderHint(QPainter::Antialiasing, true);
    const QRectF box(QRectF(rect()).adjusted(0.5, 0.5, -0.5, -0.5));
    if (m_highlighted || underMouse() || hasFocus()) {
      QPainterPath path;
      path.addRoundedRect(box, 8, 8);
      painter.fillPath(path, m_highlighted ? m_theme.rowHighlight : m_theme.rowHover);
      if (m_highlighted || hasFocus()) {
        painter.setPen(QPen(hasFocus() ? m_theme.accent : m_theme.rowHighlightLine, hasFocus() ? 1.5 : 1.0));
        painter.drawPath(path);
      }
    }
    const QRect inner(rect().adjusted(12, 9, -12, -9));
    QFont bold(font());
    bold.setBold(true);
    const QFontMetrics boldMetrics(bold);
    const int whenWidth = fontMetrics().horizontalAdvance(m_when);
    const int nameWidth = std::max(0, inner.width() - whenWidth - 10);
    painter.setPen(m_theme.muted);
    painter.drawText(QRect(inner.right() - whenWidth, inner.top(), whenWidth, boldMetrics.height()),
                     Qt::AlignRight | Qt::AlignVCenter, m_when);
    painter.setFont(bold);
    painter.setPen(m_theme.text);
    painter.drawText(QRect(inner.left(), inner.top(), nameWidth, boldMetrics.height()),
                     Qt::AlignLeft | Qt::AlignVCenter, boldMetrics.elidedText(m_name, Qt::ElideRight, nameWidth));
    painter.setFont(font());
    painter.setPen(m_theme.muted);
    painter.drawText(QRect(inner.left(), inner.top() + boldMetrics.height() + 3, inner.width(), fontMetrics().height()),
                     Qt::AlignLeft | Qt::AlignVCenter,
                     fontMetrics().elidedText(m_folder, Qt::ElideMiddle, inner.width()));
  }

  void enterEvent(QEnterEvent* event) override {
    QPushButton::enterEvent(event);
    update();
  }

  void leaveEvent(QEvent* event) override {
    QPushButton::leaveEvent(event);
    update();
  }

 private:
  Theme m_theme;
  bool m_highlighted;
  QString m_name;
  QString m_folder;
  QString m_when;
};

/**
 * The home screen photo, with rounded corners. Plays :/home/newsstand.gif when the
 * build includes it (animated), otherwise shows the still :/home/newsstand.jpg.
 */
class HomePhoto : public QWidget {
 public:
  explicit HomePhoto(QWidget* parent) : QWidget(parent) {
    // Full size when there is room; smaller in a narrow window (the photo is cropped to fit),
    // so the home screen fits half of a 1920-pixel screen.
    setSizePolicy(QSizePolicy::Maximum, QSizePolicy::Maximum);
    setMinimumSize(240, 180);
    setAccessibleName(
        NewOpenProjectPanel::tr("A boy reading on a newsstand bench next to a scanner and stacks of old magazines"));
    if (QFile::exists(QStringLiteral(":/home/newsstand.gif"))) {
      m_movie = new QMovie(QStringLiteral(":/home/newsstand.gif"), QByteArray(), this);
      m_movie->setCacheMode(QMovie::CacheAll);
      connect(m_movie, &QMovie::frameChanged, this, [this] { update(); });
      m_movie->start();
    } else {
      m_still = QPixmap(QStringLiteral(":/home/newsstand.jpg"));
    }
  }

 public:
  QSize sizeHint() const override { return {720, 540}; }

 protected:
  void paintEvent(QPaintEvent*) override {
    const QPixmap frame = m_movie ? m_movie->currentPixmap() : m_still;
    if (frame.isNull()) {
      return;
    }
    QPainter painter(this);
    painter.setRenderHint(QPainter::Antialiasing, true);
    painter.setRenderHint(QPainter::SmoothPixmapTransform, true);
    QPainterPath clip;
    clip.addRoundedRect(QRectF(rect()), 14, 14);
    painter.setClipPath(clip);
    // Fill the frame, cropping the longer side evenly.
    const QSizeF scaled = QSizeF(frame.size()).scaled(QSizeF(size()), Qt::KeepAspectRatioByExpanding);
    const QRectF target(QPointF((width() - scaled.width()) / 2, (height() - scaled.height()) / 2), scaled);
    painter.drawPixmap(target, frame, QRectF(frame.rect()));
  }

 private:
  QMovie* m_movie = nullptr;
  QPixmap m_still;
};

QLabel* textLabel(const QString& text, const QColor& color, QWidget* parent) {
  auto* label = new QLabel(text, parent);
  label->setWordWrap(true);
  label->setStyleSheet(QStringLiteral("color: %1;").arg(cssColor(color)));
  return label;
}
}  // namespace

NewOpenProjectPanel::NewOpenProjectPanel(QWidget* parent) : QWidget(parent), m_theme(themeFor(palette())) {
  setObjectName("NewOpenProjectPanel");
  const Theme& t = m_theme;

  // The recent-projects card and the title block sit side by side as one group,
  // centered in the window at a fixed size, so the layout holds from a small
  // window to full screen.
  auto* outer = new QVBoxLayout(this);
  outer->setContentsMargins(24, 24, 24, 24);
  auto* row = new QHBoxLayout();
  outer->addStretch(1);
  outer->addLayout(row);
  outer->addStretch(1);
  auto* group = new QWidget(this);
  auto* layout = new QHBoxLayout(group);
  layout->setContentsMargins(0, 0, 0, 0);
  layout->setSpacing(56);
  row->addStretch(1);
  row->addWidget(group);
  row->addStretch(1);

  // Card: recent projects.
  m_sidebar = new QWidget(group);
  m_sidebar->setObjectName("homeSidebar");
  m_sidebar->setFixedWidth(380);
  auto* side = new QVBoxLayout(m_sidebar);
  side->setContentsMargins(16, 20, 16, 16);
  side->setSpacing(10);
  auto* header = new QHBoxLayout();
  header->setContentsMargins(8, 0, 8, 0);
  auto* recentTitle = textLabel(tr("Recent projects"), t.text, m_sidebar);
  QFont headingFont = recentTitle->font();
  headingFont.setBold(true);
  headingFont.setPointSizeF(headingFont.pointSizeF() * 1.1);
  recentTitle->setFont(headingFont);
  header->addWidget(recentTitle);
  header->addStretch(1);
  m_clearButton = new QPushButton(tr("Clear list"), m_sidebar);
  m_clearButton->setObjectName("clearRecentProjects");
  m_clearButton->setFlat(true);
  m_clearButton->setCursor(Qt::PointingHandCursor);
  m_clearButton->setStyleSheet(
      QStringLiteral("QPushButton { color: %1; background: transparent; border: none; padding: 2px 4px; }"
                     "QPushButton:hover { text-decoration: underline; }")
          .arg(cssColor(t.accent)));
  header->addWidget(m_clearButton);
  side->addLayout(header);
  m_recentList = new QVBoxLayout();
  m_recentList->setSpacing(4);
  side->addLayout(m_recentList);
  side->addStretch(1);
  side->addSpacing(6);
  auto* dropHint = textLabel(tr("Drop a .ScanTailor file anywhere on this window to open it."), t.muted, m_sidebar);
  dropHint->setContentsMargins(8, 0, 8, 0);
  side->addWidget(dropHint);
  layout->addWidget(m_sidebar, 0, Qt::AlignVCenter);
  connect(m_clearButton, &QPushButton::clicked, this, &NewOpenProjectPanel::clearRecentProjects);

  // Main area: illustration, title, text and the two actions.
  auto* hero = new QWidget(group);
  auto* heroLayout = new QVBoxLayout(hero);
  heroLayout->setContentsMargins(0, 0, 0, 0);
  heroLayout->setSpacing(22);
  heroLayout->addWidget(new HomePhoto(hero), 0, Qt::AlignHCenter);

  auto* title = textLabel(QStringLiteral("ScanTailor Alternative"), t.text, hero);
  title->setWordWrap(false);
  QFont titleFont = title->font();
  titleFont.setPointSizeF(titleFont.pointSizeF() * 2.4);
  titleFont.setBold(true);
  title->setFont(titleFont);
  title->setAlignment(Qt::AlignHCenter);
  heroLayout->addWidget(title, 0, Qt::AlignHCenter);

  auto* text = textLabel(tr("Every dot, every line, every margin. Start a new project from a folder of scans, "
                            "or open one you were working on."),
                         t.muted, hero);
  text->setAlignment(Qt::AlignHCenter);
  text->setMaximumWidth(470);
  text->setMinimumWidth(280);
  QFont textFont = text->font();
  textFont.setPointSizeF(textFont.pointSizeF() * 1.15);
  text->setFont(textFont);
  text->setMinimumHeight(text->heightForWidth(280));
  heroLayout->addWidget(text, 0, Qt::AlignHCenter);

  auto* buttons = new QHBoxLayout();
  buttons->setSpacing(12);
  auto* newButton = new QPushButton(tr("New project…"), hero);
  newButton->setObjectName("newProjectButton");
  newButton->setToolTip(tr("Choose a folder of scans to start a new project (Ctrl+N)."));
  auto* openButton = new QPushButton(tr("Open project…"), hero);
  openButton->setObjectName("openProjectButton");
  openButton->setToolTip(tr("Open a saved .ScanTailor project (Ctrl+O)."));
  auto* pdfButton = new QPushButton(tr("Import PDF…"), hero);
  pdfButton->setObjectName("importPdfButton");
  pdfButton->setToolTip(tr("Turn the pages of a PDF into TIFF files and start a new project with them."));
  QFont buttonFont = newButton->font();
  buttonFont.setBold(true);
  buttonFont.setPointSizeF(buttonFont.pointSizeF() * 1.1);
  for (QPushButton* button : {newButton, openButton, pdfButton}) {
    button->setFont(buttonFont);
    button->setMinimumHeight(48);
    button->setCursor(Qt::PointingHandCursor);
  }
  newButton->setStyleSheet(QStringLiteral("QPushButton { background: %1; color: %2; border: 2px solid %1;"
                                          " border-radius: 10px; padding: 0 26px; min-height: 44px; }"
                                          "QPushButton:hover { background: %3; border-color: %3; }"
                                          "QPushButton:focus { border-color: %4; }")
                               .arg(cssColor(t.dark ? t.accentHover : t.accent), cssColor(t.onAccent),
                                    cssColor(t.dark ? t.accentHover.darker(120) : t.accentHover), cssColor(t.text)));
  const QString secondaryStyle = QStringLiteral(
                                     "QPushButton { background: %1; color: %2; border: 1px solid %3;"
                                     " border-radius: 10px; padding: 0 26px; min-height: 44px; }"
                                     "QPushButton:hover { border-color: %4; }"
                                     "QPushButton:focus { border: 2px solid %4; }")
                                     .arg(cssColor(t.dark ? t.sidebar : QColor("#ffffff")), cssColor(t.text),
                                          cssColor(t.outline), cssColor(t.accent));
  openButton->setStyleSheet(secondaryStyle);
  pdfButton->setStyleSheet(secondaryStyle);
  buttons->addStretch(1);
  buttons->addWidget(newButton);
  buttons->addWidget(openButton);
  buttons->addWidget(pdfButton);
  buttons->addStretch(1);
  heroLayout->addLayout(buttons);
  auto* version = textLabel(tr("Version %1").arg(QStringLiteral(VERSION)), t.muted, hero);
  version->setAlignment(Qt::AlignHCenter);
  heroLayout->addWidget(version, 0, Qt::AlignHCenter);
  layout->addWidget(hero, 0, Qt::AlignVCenter);

  connect(newButton, &QPushButton::clicked, this, &NewOpenProjectPanel::newProject);
  connect(openButton, &QPushButton::clicked, this, &NewOpenProjectPanel::openProject);
  connect(pdfButton, &QPushButton::clicked, this, &NewOpenProjectPanel::importPdf);

  fillRecentProjects();
  // The card is at least as tall as the title block beside it.
  m_sidebar->setMinimumHeight(hero->sizeHint().height());
}

void NewOpenProjectPanel::fillRecentProjects() {
  while (QLayoutItem* item = m_recentList->takeAt(0)) {
    delete item->widget();
    delete item;
  }
  RecentProjects rp;
  rp.read();
  if (!rp.validate()) {
    // Some project files weren't found. Write the list without them.
    rp.write();
  }
  m_clearButton->setVisible(!rp.isEmpty());
  if (rp.isEmpty()) {
    auto* none = textLabel(tr("No recent projects yet."), m_theme.muted, m_sidebar);
    none->setContentsMargins(8, 4, 8, 0);
    m_recentList->addWidget(none);
    return;
  }
  bool first = true;
  rp.enumerate(
      [this, &first](const QString& filePath) {
        auto* row = new RecentRow(filePath, first, m_theme, m_sidebar);
        first = false;
        m_recentList->addWidget(row);
        connect(row, &QPushButton::clicked, this, [this, filePath] { emit openRecentProject(filePath); });
      },
      kMaxRecent);
  // (1.0.93) Tab order as drawn: Clear list, the recent rows (they are created after the buttons,
  // so Tab used to reach them last), then New project, Open project and Import PDF.
  QWidget* previous = m_clearButton;
  for (int i = 0; i < m_recentList->count(); ++i) {
    if (QWidget* row = m_recentList->itemAt(i)->widget()) {
      QWidget::setTabOrder(previous, row);
      previous = row;
    }
  }
  if (auto* newButton = findChild<QPushButton*>(QStringLiteral("newProjectButton")))
    QWidget::setTabOrder(previous, newButton);
}

void NewOpenProjectPanel::clearRecentProjects() {
  if (QMessageBox::question(this, tr("Clear recent projects"),
                            tr("Remove all projects from the recent list? The project files are not deleted."),
                            QMessageBox::Yes | QMessageBox::Cancel, QMessageBox::Cancel)
      != QMessageBox::Yes) {
    return;
  }
  RecentProjects rp;
  rp.clear();
  rp.write();
  fillRecentProjects();
}

void NewOpenProjectPanel::paintEvent(QPaintEvent*) {
  QPainter painter(this);
  painter.fillRect(rect(), m_theme.ground);
  // The recent-projects card: rounded, with a thin border.
  painter.setRenderHint(QPainter::Antialiasing, true);
  const QRectF card(
      QRectF(QRect(m_sidebar->mapTo(this, QPoint(0, 0)), m_sidebar->size())).adjusted(0.5, 0.5, -0.5, -0.5));
  QPainterPath path;
  path.addRoundedRect(card, 12, 12);
  painter.fillPath(path, m_theme.sidebar);
  painter.setPen(QPen(m_theme.line, 1));
  painter.drawPath(path);
}  // NewOpenProjectPanel::paintEvent
