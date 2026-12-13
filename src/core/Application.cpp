// Copyright (C) 2019  Joseph Artsimovich <joseph.artsimovich@gmail.com>, 4lex4 <4lex49@zoho.com>
// Use of this source code is governed by the GNU GPLv3 license that can be found in the LICENSE file.

#include "Application.h"

#include <config.h>

#include <QDir>
#include <QDirIterator>
#include <QFileInfo>
#include <QFileOpenEvent>
#include <QFontDatabase>
#include <QTemporaryDir>

#include <utility>
#include <vector>
#include "EnglishPlurals.h"
#include "OutOfMemoryHandler.h"

Application::Application(int& argc, char** argv) : QApplication(argc, argv), m_currentLocale("en") {
  initTranslations();
  useEnglishPlurals(true);
  installKeyNameTranslator();
  initPortableVersion();
  loadFonts();
}

bool Application::notify(QObject* receiver, QEvent* e) {
  try {
    return QApplication::notify(receiver, e);
  } catch (const std::bad_alloc&) {
    OutOfMemoryHandler::instance().handleOutOfMemorySituation();
    return false;
  }
}

bool Application::event(QEvent* event) {
#ifdef Q_OS_MACOS
  if (event->type() == QEvent::FileOpen) {
    const QString path = static_cast<QFileOpenEvent*>(event)->file();
    if (!path.isEmpty()) {
      emit fileOpenRequested(path);
      return true;
    }
  }
#endif
  return QApplication::event(event);
}

void Application::installLanguage(const QString& requested) {
  // The default is the Windows locale (de_DE, fr_CA…); the files are per language (de, fr) (1.0.71).
  QString locale = requested;
  if (m_translationsMap.find(locale) == m_translationsMap.end()
      && m_translationsMap.find(locale.section('_', 0, 0)) != m_translationsMap.end()) {
    locale = locale.section('_', 0, 0);
  }
  if (m_currentLocale == locale) {
    return;
  }

  if (m_translationsMap.find(locale) != m_translationsMap.end()) {
    bool loaded = m_translator.load(m_translationsMap[locale]);

    QCoreApplication::removeTranslator(&m_translator);
    QCoreApplication::installTranslator(&m_translator);

    m_currentLocale = (loaded) ? locale : "en";
  } else {
    QCoreApplication::removeTranslator(&m_translator);

    m_currentLocale = "en";
  }
  useEnglishPlurals(m_currentLocale == QLatin1String("en"));
  installQtLanguage(m_currentLocale);
  installKeyNameTranslator();
}

// On the Mac Qt's Ctrl is the Command key and its Alt is Option, but the texts say Ctrl and Alt. The wrapper
// rewrites those names for every text of every language. It must be the first translator asked, so it is installed
// again (last installed = first asked) whenever the others changed.
void Application::installKeyNameTranslator() {
#ifdef Q_OS_MACOS
  std::vector<const QTranslator*> wrapped;
  if (m_currentLocale == QLatin1String("en")) {
    wrapped.push_back(&m_englishPlurals);
  } else {
    wrapped.push_back(&m_translator);
    if (m_qtTranslatorInstalled) {
      wrapped.push_back(&m_qtTranslator);
    }
  }
  m_keyNameTranslator.setWrapped(std::move(wrapped));
  QCoreApplication::removeTranslator(&m_keyNameTranslator);
  QCoreApplication::installTranslator(&m_keyNameTranslator);
#endif
}

void Application::useEnglishPlurals(const bool use) {
  QCoreApplication::removeTranslator(&m_englishPlurals);
  if (use && loadEnglishPlurals(m_englishPlurals)) {
    QCoreApplication::installTranslator(&m_englishPlurals);
  }
}

// Qt's standard texts (message box buttons, the Copy/Paste menu of text fields…) come from Qt's own
// qt_xx.qm next to STA's language file; before 1.0.94 they stayed English. Qt has no European
// Portuguese, so STA's Portuguese uses Qt's Brazilian Portuguese.
void Application::installQtLanguage(const QString& locale) {
  QCoreApplication::removeTranslator(&m_qtTranslator);
  m_qtTranslatorInstalled = false;
  const auto it = m_translationsMap.find(locale);
  if (locale == QLatin1String("en") || it == m_translationsMap.end())
    return;
  const QDir dir = QFileInfo(it->second).absoluteDir();
  QStringList names{QStringLiteral("qt_") + locale + QStringLiteral(".qm")};
  if (locale == QLatin1String("pt"))
    names << QStringLiteral("qt_pt_BR.qm");
  for (const QString& name : names) {
    if (QFileInfo::exists(dir.filePath(name)) && m_qtTranslator.load(dir.filePath(name))) {
      QCoreApplication::installTranslator(&m_qtTranslator);
      m_qtTranslatorInstalled = true;
      return;
    }
  }
}

const QString& Application::getCurrentLocale() const {
  return m_currentLocale;
}

std::list<QString> Application::getLanguagesList() const {
  std::list<QString> list{"en"};
  std::transform(m_translationsMap.begin(), m_translationsMap.end(), std::back_inserter(list),
                 [](const std::pair<QString, QString>& val) { return val.first; });
  return list;
}

void Application::initTranslations() {
  auto opt = Qt::SkipEmptyParts;
  const QStringList translationDirs(QString::fromUtf8(TRANSLATION_DIRS).split(QChar(':'), opt));

  // The build names the files scantailor-advanced_xx.qm; older packages used scantailor_xx.qm (1.0.71).
  const QStringList languageFileFilter{"scantailor-advanced_*.qm", "scantailor_*.qm"};
  for (const QString& path : translationDirs) {
    QDir dir = (QDir::isAbsolutePath(path)) ? QDir(path) : QDir::cleanPath(applicationDirPath() + '/' + path);
    if (dir.exists()) {
      QStringList translationFileNames = QDir(dir.path()).entryList(languageFileFilter);
      for (const QString& fileName : translationFileNames) {
        QString locale(fileName);
        locale.truncate(locale.lastIndexOf('.'));
        locale.remove(0, locale.indexOf('_') + 1);

        m_translationsMap[locale] = dir.absoluteFilePath(fileName);
      }
    }
  }
}

void Application::initPortableVersion() {
  const QString portableConfigDirName = QString::fromUtf8(PORTABLE_CONFIG_DIR);
  if (portableConfigDirName.isEmpty()) {
    return;
  }

  const QDir portableConfigPath(applicationDirPath() + '/' + portableConfigDirName);
  if ((portableConfigPath.exists() && QTemporaryDir(portableConfigPath.absolutePath()).isValid())
      || (!portableConfigPath.exists() && portableConfigPath.mkpath("."))) {
    m_portableConfigPath = portableConfigPath.absolutePath();
  }
}

void Application::loadFonts() {
  QDirIterator it(":/fonts");
  while (it.hasNext()) {
    QFontDatabase::addApplicationFont(it.next());
  }
}

bool Application::isPortableVersion() const {
  return !m_portableConfigPath.isNull();
}

const QString& Application::getPortableConfigPath() const {
  return m_portableConfigPath;
}
